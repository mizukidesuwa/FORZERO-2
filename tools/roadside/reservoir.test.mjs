import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import '../map-kit/src/world/bundled-maps.js';
import { Shape } from '../map-kit/src/core/shape.js';
import { ROAD_Y, withRandom } from '../map-kit/src/core/math.js';
import { createMapPackageScene } from '../map-kit/src/world/map-package-scene.js';
import { validateMapPackage } from '../map-kit/src/world/map-package-format.js';
import { dressReservoir } from './reservoir.mjs';

const url = new URL('../map-kit/src/world/maps/packs/tai-tam-tuk.json', import.meta.url);
const pack = validateMapPackage(JSON.parse(readFileSync(url,'utf8')));
const scene = createMapPackageScene(pack);
const { provider, authoring } = scene;

function* positions(mesh) {
  assert.ok(mesh.indices.length > 0 && mesh.indices.length % 3 === 0);
  assert.ok(mesh.vertices.every(Number.isFinite));
  assert.ok(mesh.indices.every(i => Number.isInteger(i) && i >= 0 && i*11 < mesh.vertices.length));
  for (let i=0; i<mesh.vertices.length; i+=11) yield mesh.vertices.slice(i,i+3);
}

test('the stone walk stays below the road and the house sits on existing solids', () => {
  const sinks = {masonry:new Shape(), scenery:new Shape(), foliage:new Shape()};
  const solids = structuredClone(authoring.footprints);
  withRandom(() => assert.fail('visuals consumed the placement stream'),
    () => dressReservoir(scene, pack.assets, sinks));
  assert.deepEqual(authoring.footprints,solids);
  let house = false, edge = false;
  for (const [x,y,z] of positions(sinks.masonry)) {
    const rise = y - provider.rideElevation(x,z);
    if (provider.surfaceKindAt(x,z) === 'paved') {
      assert.ok(rise > 0 && rise < ROAD_Y);
      edge = true;
    }
    if (rise > ROAD_Y) {
      assert.ok(provider.buildingAt(x,z,0));
      assert.ok(!provider.safeToRide(x,z));
      house = true;
    }
  }
  assert.ok(house && edge);
  for (const mesh of [sinks.scenery,sinks.foliage]) {
    for (const [x,y,z] of positions(mesh)) {
      assert.equal(provider.surfaceKindAt(x,z),'grass');
      assert.ok(!provider.waterHazardAt(x,z));
      if (mesh === sinks.scenery) assert.ok(y - provider.rideElevation(x,z) < .18);
    }
  }
});
