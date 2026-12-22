// @ts-check
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';

import '../../FORZERO-6/src/world/bundled-maps.js';
import { setActiveCampus } from '../../FORZERO-6/src/core/state.js';
import { buildVehicleTuning } from '../../FORZERO-6/src/ride/vehicles.js';
import { createRideSimulation } from '../../FORZERO-6/src/simulation/ride.js';
import { createRideEnvironment } from '../../FORZERO-6/src/world/ride-environment.js';
import { buildRidingScene } from '../../FORZERO-6/src/world/scene-builder.js';
import { captureSimulationWorld } from '../../FORZERO-6/src/world/simulation-world.js';

const REPO_ROOT = resolve(import.meta.dirname, '..');
const OUT_DIR = resolve(REPO_ROOT, 'build/p5-s2');

function serializeBuild(t) {
  return {
    roadSpeed: t.roadSpeed,
    grassSpeed: t.grassSpeed,
    gravelSpeed: t.gravelSpeed,
    force: t.force,
    highForce: t.highForce,
    uphillLossScale: t.uphillLossScale,
    roadGrip: t.roadGrip,
    grassGrip: t.grassGrip,
    gravelGrip: t.gravelGrip,
    rolling: t.rolling,
    grassRolling: t.grassRolling,
    gravelRolling: t.gravelRolling,
    grassSlowdown: t.grassSlowdown,
    gravelForce: t.gravelForce,
    gravelSlowdown: t.gravelSlowdown,
    gravelBrake: t.gravelBrake,
    brakePower: t.brakePower,
    brakeTurnLoss: t.brakeTurnLoss,
    steerScale: t.steerScale,
    highSteerScale: t.highSteerScale ?? t.steerScale,
    wetMitigate: t.wetMitigate,
    wetBrakeMitigate: t.wetBrakeMitigate,
    rainGrip: t.rainGrip,
    puddleMitigate: t.puddleMitigate,
    landingStability: t.landingStability,
    offroadRecoveryScale: t.offroadRecoveryScale,
    illegal: Boolean(t.illegal),
    magicGrip: Boolean(t.magicGrip),
    rocketBoost: Boolean(t.rocketBoost),
    magicGravity: Boolean(t.magicGravity),
    magicEnergy: Boolean(t.magicEnergy),
    sideWind: Boolean(t.sideWind),
    skillMidForce: t.skillTuning?.midForce ?? 1,
    skillDrain: t.skillTuning?.drain ?? 1,
    skillRecovery: t.skillTuning?.recovery ?? 1,
    skillSlipScale: t.skillTuning?.slipScale ?? 1,
  };
}

function makeInput(tick, gas, brake, sprint, steering, brakePress) {
  return {
    tick,
    gas,
    gasPressure: gas ? 1 : 0,
    brake,
    brakePressure: brake ? 1 : 0,
    digitalBrake: brake,
    brakePress,
    sprint,
    left: steering < 0,
    right: steering > 0,
    steering,
  };
}

function runTrace({ world, event, name, parts, rideMode, weather, inputFn, ticks = 600 }) {
  const prefs = { rideMode, traffic: 'off', windSpeed: 0, collision: true };
  const environment = createRideEnvironment({ campus: event.campus, id: event.id }, prefs, null, null, { weather });
  const sim = createRideSimulation({ world, event, vehicle: 'trail', parts, environment });
  const steps = [];
  let brakePress = 0;
  let wasBraking = false;
  for (let i = 0; i < ticks; i++) {
    const spec = inputFn(i);
    if (spec.brake && !wasBraking) brakePress++;
    wasBraking = spec.brake;
    const inp = makeInput(i, spec.gas, spec.brake, spec.sprint, spec.steering, brakePress);
    sim.step(inp);
    const r = sim.rider;
    const sname = r.skill === '降档增压' ? 'downshift' : (r.skill === '火箭爆发' ? 'rocket' : '');
    steps.push({
      tick: i,
      input: {
        gas: inp.gas,
        brake: inp.brake,
        digitalBrake: inp.digitalBrake,
        brakePress: inp.brakePress,
        sprint: inp.sprint,
        steering: inp.steering,
      },
      position: [r.position[0], r.position[1], r.position[2]],
      speed: r.speed,
      heading: r.heading,
      lean: r.lean,
      gear: r.gear ?? 0,
      rpm: r.rpm ?? 1300,
      energy: r.energy,
      boostBonus: r.boostBonus ?? 0,
      powerSlip: r.powerSlip ?? 0,
      frontTravel: r.suspension?.front?.travel ?? 0,
      rearTravel: r.suspension?.rear?.travel ?? 0,
      skill: sname,
      surfaceKind: r.surfaceKind,
    });
  }
  return { name, parts, rideMode, weather, ticks, steps };
}

async function main() {
  const paramsPath = resolve(REPO_ROOT, 'baselines/hk-dam-r5/params.json');
  const paramsJson = JSON.parse(await readFile(paramsPath, 'utf8'));
  const event = paramsJson.course;

  setActiveCampus(event.campus);
  buildRidingScene(event.campus);
  const world = captureSimulationWorld(event.campus, event.mapRevision);

  const buildSpecs = [
    { name: 'stock', parts: { tyres: 'stock', gears: 'stock', suspension: 'stock', brakes: 'stock', traction: 'stock' } },
    { name: 'climb', parts: { tyres: 'stock', gears: 'climb', suspension: 'stock', brakes: 'stock', traction: 'longDrive' } },
    { name: 'offroad', parts: { tyres: 'mud', gears: 'climb', suspension: 'soft', brakes: 'linked', traction: 'longDrive' } },
    { name: 'circuit', parts: { tyres: 'road', gears: 'speed', suspension: 'stiff', brakes: 'frontDisc', traction: 'quickEngage' } },
    { name: 'illegal', parts: { tyres: 'glue', gears: 'rocket', suspension: 'gravity', brakes: 'stock', traction: 'stock' } },
    { name: 'usedCap', parts: { tyres: 'usedSlick', gears: 'capacitor', suspension: 'usedFrame', brakes: 'stock', traction: 'stock' } },
  ];

  const builds = buildSpecs.map(s => ({
    name: s.name,
    parts: s.parts,
    expected: serializeBuild(buildVehicleTuning('trail', s.parts)),
  }));

  const traceA = runTrace({
    world,
    event,
    name: 'trail-stock-advanced-day',
    parts: buildSpecs[0].parts,
    rideMode: 'advanced',
    weather: 'day',
    inputFn: i => {
      if (i < 120) return { gas: true, brake: false, sprint: false, steering: 0.0 };
      if (i < 180) return { gas: true, brake: false, sprint: false, steering: 0.18 };
      if (i < 320) return { gas: true, brake: false, sprint: true, steering: 0.22 };
      if (i < 380) return { gas: false, brake: true, sprint: false, steering: 0.30 };
      if (i < 460) return { gas: false, brake: false, sprint: false, steering: -0.10 };
      return { gas: true, brake: false, sprint: true, steering: 0.0 };
    },
  });

  const traceB = runTrace({
    world,
    event,
    name: 'trail-circuit-pro-rain',
    parts: buildSpecs[3].parts,
    rideMode: 'pro',
    weather: 'rain',
    inputFn: i => {
      if (i < 150) return { gas: true, brake: false, sprint: false, steering: 0.0 };
      if (i < 210) return { gas: true, brake: false, sprint: true, steering: 0.0 };
      if (i < 330) return { gas: true, brake: false, sprint: true, steering: 0.55 };
      if (i < 420) return { gas: false, brake: true, sprint: false, steering: 0.20 };
      return { gas: true, brake: false, sprint: true, steering: 0.0 };
    },
  });

  await mkdir(OUT_DIR, { recursive: true });
  const outPath = join(OUT_DIR, 'trail-parity-ref.json');
  await writeFile(outPath, JSON.stringify({ schema: 'forzero-trail-parity-v1', course: event, builds, traces: [traceA, traceB] }, null, 2));

  const aEnd = traceA.steps[traceA.steps.length - 1];
  const bPeakSlip = Math.max(...traceB.steps.map(s => s.powerSlip));
  const aMaxGear = Math.max(...traceA.steps.map(s => s.gear));
  console.log(`[OK] Wrote ${outPath}`);
  console.log(`  Trace A maxGear=${aMaxGear}, endSpeed=${(aEnd.speed * 3.6).toFixed(2)} km/h, endGear=G${aEnd.gear + 1}`);
  console.log(`  Trace B peakPowerSlip=${bPeakSlip.toFixed(4)}, endSpeed=${(traceB.steps[traceB.steps.length - 1].speed * 3.6).toFixed(2)} km/h`);
}

main().catch(err => {
  console.error(err);
  process.exit(1);
});
