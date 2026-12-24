// @ts-check
import assert from 'node:assert/strict';
import {buildCliffOutcropPolyLots} from '../../../roadside/rock-colliders.mjs';

// Both exporters must use the same bridge piers, rock prisms and clearance.
export function packageWorld(pack,scene,mapColliderMargin,spawns,puddles) {
  const bridgeSpecs = pack.assets.filter(a => a.id === 'cycle-footbridge');
  const bridges = scene.authoring.bridges.map((br, idx) => {
    const spec = bridgeSpecs[idx];
    return {
      x: spec.x, z: spec.z, yaw: br.yaw, half: br.half, w: br.w, run: br.run, top: br.top,
      feet: [br.height(-1, br.run), br.height(1, br.run)],
    };
  });
  const pierBridgeIndex = [];
  scene.authoring.bridges.forEach((br, bIdx) => {
    for (let p = 0; p < br.piers.length; p++) pierBridgeIndex.push(bIdx);
  });
  const cliffOutcropSpecs = pack.assets.filter(a => a.id === 'cliff-outcrop' && a.collides);
  const cliffFpKeys = new Map();
  for (const spec of cliffOutcropSpecs) {
    const key = `${spec.x.toFixed(4)}|${spec.z.toFixed(4)}|${(spec.width * 0.9).toFixed(4)}|${(spec.depth * 0.9).toFixed(4)}|${(spec.yaw ?? 0).toFixed(4)}`;
    cliffFpKeys.set(key, (cliffFpKeys.get(key) ?? 0) + 1);
  }
  const dx = (pack.bounds.maxX - pack.bounds.minX) / (pack.terrain.columns - 1);
  const dz = (pack.bounds.maxZ - pack.bounds.minZ) / (pack.terrain.rows - 1);
  const elev = (x,z) => scene.provider.rideElevation(
    Math.max(pack.bounds.minX,Math.min(x,pack.bounds.maxX)),
    Math.max(pack.bounds.minZ,Math.min(z,pack.bounds.maxZ)));
  // Build exact quarry-block bottom bounds (groundInset=0.12m, minus 1.80m rider
  // head clearance so overhanging slabs do not block ground underneath them).
  const quarrySpecs = pack.assets.filter(a => a.id === 'quarry-block' && a.collides);
  const quarryLowByKey = new Map();
  for (const spec of quarrySpecs) {
    const key = `${spec.x.toFixed(4)}|${spec.z.toFixed(4)}|${spec.width.toFixed(4)}|${spec.depth.toFixed(4)}|${(spec.yaw ?? 0).toFixed(4)}`;
    const sy = elev(spec.x, spec.z);
    quarryLowByKey.set(key, sy - 0.12 - 1.80);
  }
  let removedCliffFps = 0;
  let updatedQuarryLows = 0;
  const footprints = [];
  for (let idx = 0; idx < scene.authoring.footprints.length; idx++) {
    const lot = scene.authoring.footprints[idx];
    const bi = idx < pierBridgeIndex.length ? pierBridgeIndex[idx] : -1;
    const key = `${lot.x.toFixed(4)}|${lot.z.toFixed(4)}|${lot.w.toFixed(4)}|${lot.depth.toFixed(4)}|${(lot.yaw ?? 0).toFixed(4)}`;
    if (bi < 0 && (cliffFpKeys.get(key) ?? 0) > 0) {
      cliffFpKeys.set(key, cliffFpKeys.get(key) - 1);
      removedCliffFps++;
      continue;
    }
    let low = -Infinity;
    if (bi < 0 && quarryLowByKey.has(key)) {
      low = quarryLowByKey.get(key);
      updatedQuarryLows++;
    }
    footprints.push({
      x: lot.x, z: lot.z, w: lot.w, depth: lot.depth,
      yaw: lot.yaw ?? 0, low, height: lot.height ?? Infinity,
      c: lot.c ?? 1, s: lot.s ?? 0,
      bridgeIndex: bi,
    });
  }
  assert.equal(removedCliffFps, cliffOutcropSpecs.length, `Expected to replace ${cliffOutcropSpecs.length} cliff-outcrop footprints, got ${removedCliffFps}`);
  assert.equal(updatedQuarryLows, quarrySpecs.length, `Expected to set low on ${quarrySpecs.length} quarry-block footprints, got ${updatedQuarryLows}`);
  const polyLots = cliffOutcropSpecs.flatMap(spec => buildCliffOutcropPolyLots(spec, elev, 0.0, 1.8));
  return {
    id: pack.id,
    mapRevision: pack.mapRevision,
    mapColliderMargin,
    bounds: pack.bounds,
    terrainInterp: 0,
    terrainWest: pack.bounds.minX,
    terrainNorth: pack.bounds.minZ,
    terrainDx: dx,
    terrainDz: dz,
    terrainCols: pack.terrain.columns,
    terrainRows: pack.terrain.rows,
    flags: 0,
    spawns,
    heights: pack.terrain.heights,
    roads: pack.roads.map(r => ({ mode: 0, surface: r.surface, halfWidth: r.halfWidth, points: r.points })),
    waterBoxes: pack.water ?? [],
    waterPolys: [],
    waterIslands: [],
    grassPolys: [],
    pavedTris: [],
    cliffs: pack.cliffs ?? [],
    bridges,
    flyoverDecks: [],
    footprints,
    polyLots,
    trees: [],
    puddles: puddles,
  };
}
