// @ts-check
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFile, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';

import '../../../FORZERO-6/src/world/bundled-maps.js';
import { mapColliderMargin } from '../../../FORZERO-6/src/data/map-authoring.js';
import { rainPuddleSites } from '../../../FORZERO-6/src/world/environment.js';
import { createMapPackageScene } from '../../../FORZERO-6/src/world/map-package-scene.js';
import { validateMapPackage } from '../../../FORZERO-6/src/world/map-package-format.js';

const REPO_ROOT = resolve(import.meta.dirname, '../..');
const FORZERO6_ROOT = resolve(REPO_ROOT, '../FORZERO-6');
const PACK_PATH = join(FORZERO6_ROOT, 'src/world/maps/packs/tai-tam-tuk.json');
const OUT_PATH = join(REPO_ROOT, 'baselines/hk-dam-r5/world-tai-tam-tuk-r5.json');

async function main() {
  const rawBuf = await readFile(PACK_PATH);
  const sha256 = createHash('sha256').update(rawBuf).digest('hex');
  const pack = validateMapPackage(JSON.parse(rawBuf.toString('utf8')));
  assert.equal(pack.id, 'tai-tam-tuk');
  assert.equal(pack.mapRevision, '5');

  const scene = createMapPackageScene(pack);
  const bridgeSpecs = pack.assets.filter(a => a.id === 'cycle-footbridge');
  assert.equal(bridgeSpecs.length, scene.authoring.bridges.length);

  const bridges = scene.authoring.bridges.map((br, idx) => {
    const spec = bridgeSpecs[idx];
    return {
      x: spec.x,
      z: spec.z,
      yaw: br.yaw,
      half: br.half,
      w: br.w,
      run: br.run,
      top: br.top,
      feet: [br.height(-1, br.run), br.height(1, br.run)],
    };
  });

  // In createMapPackageScene, bridge piers are pushed first into authoring.footprints in exact bridge/pier order.
  const pierCounts = scene.authoring.bridges.map(br => br.piers.length);
  const pierBridgeIndex = [];
  for (let bIdx = 0; bIdx < pierCounts.length; ++bIdx) {
    for (let p = 0; p < pierCounts[bIdx]; ++p) pierBridgeIndex.push(bIdx);
  }

  const footprints = scene.authoring.footprints.map((lot, idx) => ({
    x: lot.x,
    z: lot.z,
    w: lot.w,
    depth: lot.depth,
    yaw: lot.yaw ?? 0,
    height: lot.height ?? null,
    c: lot.c ?? 1,
    s: lot.s ?? 0,
    bridgeIndex: idx < pierBridgeIndex.length ? pierBridgeIndex[idx] : -1,
  }));

  const puddles = rainPuddleSites('tai-tam-tuk').map(p => ({
    x: p.x,
    z: p.z,
    r: p.r,
    r2: p.r2,
  }));

  const payload = {
    schema: 'forzero-world-query-v1',
    provenance: {
      sourcePack: '../FORZERO-6/src/world/maps/packs/tai-tam-tuk.json',
      sha256,
    },
    id: pack.id,
    mapRevision: pack.mapRevision,
    mapColliderMargin,
    bounds: pack.bounds,
    terrain: {
      columns: pack.terrain.columns,
      rows: pack.terrain.rows,
      heights: pack.terrain.heights,
    },
    roads: pack.roads.map(r => ({
      id: r.id,
      surface: r.surface,
      halfWidth: r.halfWidth,
      points: r.points,
    })),
    water: pack.water ?? [],
    cliffs: pack.cliffs ?? [],
    bridges,
    footprints,
    puddles,
  };

  await writeFile(OUT_PATH, JSON.stringify(payload) + '\n');
  console.log('[OK] Exported', OUT_PATH);
  console.log({
    id: payload.id,
    mapRevision: payload.mapRevision,
    heights: payload.terrain.heights.length,
    roads: payload.roads.length,
    water: payload.water.length,
    cliffs: payload.cliffs.length,
    bridges: payload.bridges.length,
    footprints: payload.footprints.length,
    puddles: payload.puddles.length,
  });
}

main().catch(err => {
  console.error(err);
  process.exit(1);
});
