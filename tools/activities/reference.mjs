// Read-only reference run against FORZERO 6, with in-memory profiles only.
// node tools/activities/reference.mjs --check
import assert from 'node:assert/strict';
import { readFile, writeFile } from 'node:fs/promises';
import '../../../FORZERO-6/src/world/bundled-maps.js';
import { coursesByCampus } from '../../../FORZERO-6/src/world/scene-builder.js';
import { bindGameplayProfile } from '../../../FORZERO-6/src/core/gameplay-profiles.js';
import { stockBike } from '../../../FORZERO-6/src/ride/vehicles.js';
import { createWorldQuery } from '../../../FORZERO-6/src/world/query.js';
import { networkForCampus } from '../../../FORZERO-6/src/world/seed-courses.js';
import { authorMedalTime, vehicleBenchmark } from '../../../FORZERO-6/src/race/records.js';
import { createShadowChase } from '../../../FORZERO-6/src/race/chase.js';
import { CampusCourier, courierLandmarks } from '../../../FORZERO-6/src/race/courier.js';
import { courierDirections } from '../../../FORZERO-6/src/world/courier-directions.js';

const result = [];
const guides = [];
for (const [campus, [event]] of Object.entries(coursesByCampus)) {
  const profile = bindGameplayProfile('test-' + campus, null);
  const world = createWorldQuery(campus, event.mapRevision);
  const network = networkForCampus(campus, event.mapRevision);
  const rider = { position: world.courseGround(event, event.spawn), vehicle: 'bike', bike: stockBike };
  const chase = [];
  for (const [vehicle, difficulty] of [['bike','standard'], ['trail','strong']]) {
    const session = createShadowChase();
    const { run, medals } = vehicleBenchmark(event, vehicle);
    const targetMs = difficulty === 'strong' ? authorMedalTime(event, vehicle) : medals.gold;
    assert.ok(session.start({ event, vehicle, difficulty, reference: run, targetMs, network, seed: 431, profile }));
    const samples = [];
    for (let tick = 0; tick <= 1440 && session.isRunning(); ++tick) {
      if (tick) session.tick(1/120, rider);
      if (tick % 360 === 0) {
        const { position, heading, speed, travel, steering } = session.runnerPose;
        samples.push([tick, ...position, heading, speed, travel, steering]);
      }
    }
    chase.push({ vehicle, difficulty, samples });
    session.stop();
  }
  const courier = CampusCourier;
  assert.ok(courier.start(campus, rider.position, rider, { profile }));
  const orders = [];
  for (let i = 0; i < 4; ++i) {
    const guide = courierDirections(network, courier.target.p, world.trafficElevation).update(rider.position, 0);
    orders.push({
      stops: courier.orders.map(s => s.id), target: courier.target.id, remaining: courier.remaining,
      distance: guide.distance, heading: guide.heading, line: guide.line?.length ?? 0, turn: guide.cue?.turn ?? 0,
    });
    rider.position = courier.orders.at(-1).p;
    courier.tick(1/120, rider, campus, i * 1000/120);
  }
  courier.stop();
  result.push({ campus, id: event.id, roadSpeed: stockBike.roadSpeed, chase, orders });

  // Each destination gets a slow and fast approach from the same position,
  // a step along the rendered line, and a detour to a different street.
  const sites = courierLandmarks(campus);
  for (const [i,site] of sites.entries()) {
    const planner = courierDirections(network, site.p, world.trafficElevation);
    const start = sites[(i+1)%sites.length].p;
    const slow = planner.update(start,4), fast = planner.update(start,16);
    const next = planner.update(fast.line?.[1] ?? start,9);
    const detour = planner.update(sites[(i+2)%sites.length].p,10);
    const values = [slow,fast,next,detour].map(g =>
      [g.distance,g.heading,g.line?.length ?? 0,g.cue?.turn ?? 0,g.cue?.distance ?? 0,g.cue?.now ?? false]);
    guides.push({campus,id:site.id,values});
  }
}
assert.equal(result.length, 8);
assert.equal(guides.length, 101);
const file = new URL('./reference.json', import.meta.url);
const guideFile = new URL('./guides.json', import.meta.url);
if (process.argv[2] === '--check') {
  assert.deepEqual(JSON.parse(await readFile(file, 'utf8')), JSON.parse(JSON.stringify(result)));
  assert.deepEqual(JSON.parse(await readFile(guideFile, 'utf8')), JSON.parse(JSON.stringify(guides)));
} else if (process.argv[2] === '--write-guides') {
  await writeFile(guideFile, '[\n' + guides.map(row => JSON.stringify(row)).join(',\n') + '\n]\n');
} else {
  assert.equal(process.argv[2], '--write');
  await writeFile(file, '[\n' + result.map(row => JSON.stringify(row)).join(',\n') + '\n]\n');
}
console.log(result.length + ' maps, two chase difficulties and four courier legs per map, ' + guides.length + ' destinations.');
