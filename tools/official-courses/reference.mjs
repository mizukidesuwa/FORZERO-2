// @ts-check
// Optional same-input diagnostic for the four FORZERO 6 ride fixtures.
// node tools/official-courses/reference.mjs
// build/forzero_official_ride_check.exe --reference
import assert from 'node:assert/strict';
import { readFile, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import '../../../FORZERO-6/src/world/bundled-maps.js';
import { STEP_MS } from '../../../FORZERO-6/src/core/clock.js';
import { clamp } from '../../../FORZERO-6/src/core/math.js';
import { setActiveCampus } from '../../../FORZERO-6/src/core/state.js';
import { RIDE_RULES_REVISION } from '../../../FORZERO-6/src/data/ride-controls.js';
import { crossesRaceLine } from '../../../FORZERO-6/src/race/records.js';
import { createRideSimulation } from '../../../FORZERO-6/src/simulation/ride.js';
import { along, plannedSpeed } from '../../../FORZERO-6/src/world/geometry.js';
import { createRideEnvironment } from '../../../FORZERO-6/src/world/ride-environment.js';
import { resolveRouteRef } from '../../../FORZERO-6/src/world/route-resolver.js';
import { coursesByCampus, buildRidingScene } from '../../../FORZERO-6/src/world/scene-builder.js';
import { captureSimulationWorld } from '../../../FORZERO-6/src/world/simulation-world.js';
import { driveFixedCourse } from '../../../FORZERO-6/scripts/lib/drive-fixed-course.mjs';

const dir = resolve(import.meta.dirname, '../../build/official-courses');
const fixtures = JSON.parse(await readFile(join(dir, 'ride.json'), 'utf8'));
const prefs = { rideMode: 'standard', traffic: 'off', windSpeed: 0, collision: true };
let active;
for (const { campus, code, designed } of fixtures) {
  if (designed) continue;
  const ref = resolveRouteRef(code, { coursesByCampus });
  assert.ok(ref && ref.code === code);
  const { event } = ref;
  if (active !== campus) {
    setActiveCampus(campus);
    buildRidingScene(campus);
    active = campus;
  }
  const world = captureSimulationWorld(campus, event.mapRevision);
  const environment = createRideEnvironment({ campus, id: event.id }, prefs, null, null, { weather: 'day' });
  for (const vehicle of ['bike', 'trail']) {
    const sim = createRideSimulation({ world, event, vehicle, parts: {}, environment });
    /** @type {string[]} */
    const lines = [];
    let gate = 0, finish = 0;
    const trial = {
      phase: 'race', event, rider: sim.rider,
      /** @param {{gas:boolean,brake:boolean,left:boolean,right:boolean}} input */
      step(input) {
        const before = sim.step(input);
        const r = sim.rider;
        lines.push([+input.gas, +input.brake, +input.left, +input.right, ...r.position, r.speed, r.heading].join(' '));
        const fraction = crossesRaceLine(event.gates[gate], before, r.position, event, world.query);
        if (fraction !== null && ++gate === event.gates.length) {
          finish = (sim.ticks - 1 + fraction) * STEP_MS;
          this.phase = 'done';
        }
      },
    };
    driveFixedCourse(trial, { along, clamp, plannedSpeed }, { limitSeconds: Math.ceil(event.length / 5) + 40 });
    assert.equal(trial.phase, 'done');
    const header = [RIDE_RULES_REVISION, event.mapRevision, lines.length, finish].join(' ');
    await writeFile(join(dir, code + '.' + vehicle + '.txt'), [header, ...lines].join('\n') + '\n');
    console.log(code, vehicle, header);
  }
}
