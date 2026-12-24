import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { readFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import { supportsRouteSource } from '../src/data/maps.js';
import { COURIER_KEY, courierLandmarks, readExplorerProgress } from '../src/race/courier.js';
import { courseLayoutFingerprint } from '../src/race/route-layout.js';
import {
  buildRidingScene, canonicalRouteKey, checkpointRecordKey, coursesByCampus, createWorldQuery, loadBest, routeHash,
  readGhostFile, resolveMap, resolveRouteRef, routeRefForCourse, setActiveCampus, setStorage,
} from '../src/test-exports.js';
import { installHarbor } from './fixtures/harbor-map.mjs';

const missingBudget = spawnSync(process.execPath, ['--input-type=module', '-e', `
  import { mapDefinition, registerMapDefinition } from './src/data/maps.js';
  registerMapDefinition({ ...mapDefinition('whut'), id: 'missing-budget' });
  await import('./scripts/verify-map-assets-perf.mjs');
`], { cwd: resolve(import.meta.dirname, '..'), encoding: 'utf8' });
assert.equal(missingBudget.status, 1);
assert.match(missingBudget.stderr, /Missing map asset performance baseline: missing-budget/);

const harbor = installHarbor();
const code = 'R1.harbor.f.ring.forward.1';
const route = routeRefForCourse(harbor.course).route;
assert.equal(routeRefForCourse(harbor.course).code, code);
assert.equal(resolveRouteRef(code).event, harbor.course);
assert.equal(supportsRouteSource('harbor', 'fixed'), true);
for (const [source, routeCode] of [
  ['seed', 'R1.harbor.s.S2-326.forward.1'],
  ['network', 'R1.harbor.n.harbor-network.forward.1.e0~1'],
]) {
  assert.equal(supportsRouteSource('harbor', source), false);
  assert.equal(resolveRouteRef(routeCode), null);
}

const gateCode = 'R1.szu.f.dujuan-climb.forward.1';
const resolved = resolveRouteRef(gateCode);
assert.equal(routeHash(canonicalRouteKey(resolved.route)), '8e6ac5db');
assert.equal(resolved.layout, '10f1945d');
assert.equal(routeRefForCourse(resolved.event).route.layout, resolved.layout);
const gates = resolved.event.gates.map((gate, index) => index === 0
  ? { ...gate, p: [gate.p[0] + 2, ...gate.p.slice(1)] } : gate);
const altered = { ...resolved.event, gates };
const changedCourses = { szu: [altered] };
assert.equal(resolveRouteRef(gateCode, { coursesByCampus: changedCourses }).layout, '53948305');
assert.equal(courseLayoutFingerprint(altered), '53948305');
assert.equal(resolveRouteRef(resolved.route, { coursesByCampus: changedCourses }), null);

const mapFixture = JSON.parse(await readFile(new URL('./fixtures/map-regression.json', import.meta.url), 'utf8'));
const store = new Map();
setStorage({ getItem: key => store.get(key) ?? null });
for (const [id, snapshot] of Object.entries(mapFixture)) {
  const ghost = readGhostFile(JSON.stringify(snapshot.ghost));
  const event = coursesByCampus[id].find(course => course.id === ghost.course.id);
  assert.equal(resolveRouteRef(routeRefForCourse(event).code).layout, ghost.course.layout);
  store.set(checkpointRecordKey(event, 'bike'), JSON.stringify(ghost.run));
  assert.equal(loadBest(event).time, ghost.run.time);
}
const realRing = coursesByCampus.szu.find(course => course.id === 'ring');
assert.notEqual(checkpointRecordKey(realRing, 'bike'), checkpointRecordKey(harbor.course, 'bike'));
store.set(checkpointRecordKey(harbor.course, 'bike'), JSON.stringify(harbor.course.benchmark));
assert.equal(loadBest(harbor.course).time, harbor.course.benchmark.time);
assert.equal(loadBest(realRing).time, mapFixture.szu.ghost.run.time);

const originalSites = courierLandmarks('szu');
const renamedCourses = { szu: coursesByCampus.szu.map(event => event.id === 'lakes'
  ? { ...event, gates: event.gates.map(g => g.name === '上文山湖' ? { ...g, name: '改名后的文山湖' } : g) } : event) };
const renamedSites = courierLandmarks('szu', renamedCourses);
assert.equal(originalSites.length, 10);
assert.deepEqual(renamedSites, originalSites);
store.set(COURIER_KEY, JSON.stringify({ discovered: { szu: ['文山湖畔'] } }));
assert.deepEqual(readExplorerProgress().discovered.szu, ['wenshan-lakeside']);

const harborV1 = resolveMap('harbor', '1');
const installV2 = () => installHarbor({ mapRevision: '2', height: 3, rotation: Math.PI / 2, barrierX: 170 });
const harborV2 = installV2();
setActiveCampus('harbor');
buildRidingScene('harbor');
const query = createWorldQuery('harbor');
assert.ok(query.buildingAt(170, 0));
assert.equal(query.terrainMeshHeight(50, 0), 3);
assert.equal(harborV1.rideElevation(50, 0), 0);
assert.equal(resolveMap('harbor', '2').rideElevation(50, 0), 3);
assert.equal(resolveMap('harbor', 'missing'), null);
assert.notDeepEqual(harborV1.projection(320, 240).project([150, 0, 0]),
  resolveMap('harbor', '2').projection(320, 240).project([150, 0, 0]));
assert.ok(Object.isFrozen(harborV1.polylines[0][0]));
assert.equal(resolveRouteRef(code).event, harborV2.course);
assert.equal(resolveRouteRef(code, { mapRevision: '1' }).event, harbor.course);
assert.ok(query.buildingAt(170, 0), 'opening the old revision leaves active collision in place');

console.log('Map registration, capability limits, ghosts and revision isolation passed');
