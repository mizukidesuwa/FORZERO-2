import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { readFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import { supportsRouteSource } from '../src/data/maps.js';
import { courierLandmarks } from '../src/race/courier.js';
import { courseLayoutFingerprint } from '../src/race/route-layout.js';
import { buildRidingScene, coursesByCampus } from '../src/world/scene-builder.js';
import { createWorldQuery } from '../src/world/query.js';
import { resolveMap } from '../src/world/registry.js';
import { resolveRouteRef, routeRefForCourse } from '../src/world/route-resolver.js';
import { canonicalRouteKey } from '../src/race/route-key.js';
import { setActiveCampus } from '../src/core/state.js';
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

const gateCode = 'R1.bloomsbury.f.quad.forward.1';
const resolved = resolveRouteRef(gateCode);
assert.equal(resolved.layout, '1ee95fd5');
assert.equal(routeRefForCourse(resolved.event).route.layout, resolved.layout);
const gates = resolved.event.gates.map((gate,index)=>index === 0
  ? { ...gate, p: [gate.p[0] + 2, ...gate.p.slice(1)] } : gate);
const altered = { ...resolved.event, gates };
const changedCourses = { bloomsbury: [altered] };
assert.notEqual(courseLayoutFingerprint(altered), resolved.layout);
assert.equal(resolveRouteRef(gateCode, { coursesByCampus: changedCourses }).layout, courseLayoutFingerprint(altered));
assert.equal(resolveRouteRef(resolved.route, { coursesByCampus: changedCourses }), null);
assert.notEqual(canonicalRouteKey(resolved.route), canonicalRouteKey(route));

const fixtures = JSON.parse(await readFile(new URL('./fixtures/map-registered-regression.json', import.meta.url), 'utf8'));
for (const [id, {ghost}] of Object.entries(fixtures)) {
  const event = coursesByCampus[id].find(course => course.id === ghost.course.id);
  assert.equal(resolveRouteRef(routeRefForCourse(event).code).layout, ghost.course.layout);
  const renamed = { [id]: coursesByCampus[id].map(c => ({...c,gates:c.gates.map(g=>({...g,name:'renamed'}))})) };
  const sites = courierLandmarks(id,coursesByCampus);
  assert.deepEqual(courierLandmarks(id,renamed),sites);
}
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

console.log('Map registration, capability limits, geometry and revision isolation passed');
