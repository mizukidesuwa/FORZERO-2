// @ts-check
// node tools/route-workshop/export.mjs [--check]
import assert from 'node:assert/strict';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import '../../../FORZERO-6/src/world/bundled-maps.js';
import { mapDefinition, mapDefinitions } from '../../../FORZERO-6/src/data/maps.js';
import { routeRules, workshopGates } from '../../../FORZERO-6/src/data/routes.js';
import { buildCustomNetworkRoute } from '../../../FORZERO-6/src/world/route-builder.js';
import { campusLayout } from '../../../FORZERO-6/src/world/maps/campuses/layout.js';
import { campusGeometry } from '../../../FORZERO-6/src/data/campus-survey.js';
import { deriveCourseVariant } from '../../../FORZERO-6/src/race/course-variants.js';
import { createWorldQuery } from '../../../FORZERO-6/src/world/query.js';
import { resolveRouteRef } from '../../../FORZERO-6/src/world/route-resolver.js';
import { makeNetworkCourse, networkForCampus } from '../../../FORZERO-6/src/world/seed-courses.js';
import { getCampusProvider } from '../../../FORZERO-6/src/world/registry.js';
import { validateMapPackage } from '../../../FORZERO-6/src/world/map-package-format.js';

const root = resolve(import.meta.dirname, '../..');
const output = join(root, 'build/route-workshop');
const check = process.argv[2] === '--check';
assert.equal(process.argv.length, check ? 3 : 2, 'Usage: node tools/route-workshop/export.mjs [--check]');

/** Check the road block written by tools/export-maps.mjs (encodeFzwqV1). */
async function checkHongKong() {
  const id = 'tai-tam-tuk';
  const source = join(root, '../FORZERO-6/src/world/maps/packs', id + '.json');
  const pack = validateMapPackage(JSON.parse(await readFile(source, 'utf8')));
  assert.equal(pack.id, id);
  assert.equal(pack.mapRevision, '5');
  const provider = getCampusProvider(id, pack.mapRevision);
  assert.ok(provider);
  assert.equal(mapDefinition(id, pack.mapRevision)?.workshop, undefined);
  assert.equal(provider.buildNetwork, undefined);
  assert.equal(networkForCampus(id, pack.mapRevision), null);

  const world = await readFile(join(root, 'assets/maps', id, 'world.fzwq'));
  assert.equal(world.toString('ascii', 0, 4), 'FZWQ');
  assert.equal(world.readUInt32LE(4), 1);
  assert.equal(world.toString('utf8', 12, 44).split('\0')[0], id);
  assert.equal(world.toString('utf8', 44, 76).split('\0')[0], pack.mapRevision);
  let pos = 164; // Header followed by spawn records and terrain heights.
  pos += 4 + world.readUInt32LE(pos) * 120;
  pos += 4 + world.readUInt32LE(pos) * 8;
  assert.equal(world.readUInt32LE(pos), pack.roads.length);
  pos += 4;
  let count = 0;
  const surfaces = new Map([['paved', 0], ['dirt', 1], ['gravel', 2], ['grass', 3]]);
  for (const road of pack.roads) {
    assert.equal(world[pos], 0, road.id + ' spline mode');
    assert.equal(world[pos + 1], surfaces.get(road.surface), road.id + ' surface');
    assert.equal(world.readDoubleLE(pos + 4), road.halfWidth, road.id + ' half-width');
    assert.equal(world.readUInt32LE(pos + 12), road.points.length, road.id + ' point count');
    pos += 16;
    for (const [i, point] of road.points.entries()) {
      assert.deepEqual([world.readDoubleLE(pos), world.readDoubleLE(pos + 8)], point, road.id + ' point ' + i);
      pos += 16;
      count++;
    }
  }
  console.log(id, pack.mapRevision, pack.roads.length, 'roads and', count, 'control points match. No source workshop.');
}

/** Keep source order for nearest-node ties and equal-cost Dijkstra choices.
 * @param {string} campus @param {ReturnType<typeof networkForCampus>} network */
function snapshot(campus, network) {
  const { revision, minimum, maximum, approach, points, endpoints } = network;
  const paths = [];
  const indices = new Map();
  const edges = [];
  for (const id of network.edgeIds) {
    const original = network.edgeById(id);
    const { path, ...edge } = original;
    if (!indices.has(path)) indices.set(path, paths.push(path) - 1);
    edges.push({ ...edge, pathIndex: indices.get(path), reverse: network.edgeById(id, -1).id,
      gateHalfWidth: network.gateHalfWidth(original), elevated: network.elevated?.(original) || undefined });
  }
  // Preserve the continuous deck profile for timing stations between collision samples.
  const plan = ['gdut','zzu','whut'].includes(campus) ? getCampusProvider(campus)?.getCampusPlan?.() : null;
  const ramps = plan ? campusLayout(plan).lines.filter(line => line.kind === 'deck').map(line => {
    const [a,b] = line.nodes.map(id => plan.nodes[id]);
    return { x0:a[0], x1:b[0], z:a[1], half:line.half, ramp:campusGeometry.ramp, clearance:campusGeometry.clearance };
  }) : [];
  return {
    ramps, campus, mapRevision: mapDefinition(campus)?.mapRevision, revision, minimum, maximum, approach,
    routeRules, workshopGates, points, endpoints, roadNames: network.roadNames, paths, edges,
  };
}

/** @param {ReturnType<typeof snapshot>} data */
function restore(data) {
  const byId = new Map();
  const edges = new Map();
  for (const id of Object.keys(data.points)) edges.set(id, []);
  for (const { pathIndex, ...item } of data.edges) {
    const edge = { ...item, path: data.paths[pathIndex] };
    assert.ok(edge.path && edges.has(edge.to) && !byId.has(edge.id), edge.id);
    byId.set(edge.id, edge);
    edges.get(edge.from).push(edge);
  }
  return {
    ...data, edges,
    edgeById(id, direction = 1) {
      const edge = byId.get(id);
      return (direction === 1 ? edge : byId.get(edge?.reverse)) ?? null;
    },
    gateHalfWidth: edge => edge.gateHalfWidth,
    elevated: edge => Boolean(edge.elevated),
  };
}

// Retain the London regression pair from verify-route-builder-chase.mjs. Exercise
// bridges, the WHUT underpass and endpoints without landmarks.
/** @type {Record<string, string[]>} */
const routes = {
  bloomsbury: [
    '-262,236.5 295,437.8',
    '-551.7,876.8 -727.5,10.2 741.2,-751.2 1500.3,648 182.6,843.8 557,102.4 -551.7,876.8',
  ],
  shunde2: [
    'gate westEntry westCrossing westFork dikeVillageFork villageWestMerge villageCrossing villageExit',
    'bridgeNorth gate westEntry villageExit bridgeSouth eastEntry bridgeNorth',
  ],
  gdut: [
    'westJoin park eastJoin rampW rampE midGate metro eastRd outerEast outerB outerA south',
    'southArts arts library square eastJunction lab4 lab3 lab2 lab1 csEast cs admin complex southArts',
  ],
  zzu: [
    'southR fiveE tech sci pei towerE yu artsS qimingN yuEnd east',
    'southL pine north med southR southL',
  ],
  whut: [
    'alley three',
    'main eastGate northB north court jhN jhWest jh main',
    'dorm nh west boW bo boE ridge east circle portal mouth exit turn plaza bend jh main eastGate',
  ],
  yuehai: [
    'p211 p212 p206 p207 p208 p209 p719 p708 p925 p926 p462 p927 p308 p928 p1358 p1359',
    'p236 p237 p266 p271 p270 p275 p274 p285 p299 p233 p234 p235 p236',
  ],
};

/** @param {string} campus @param {ReturnType<typeof networkForCampus>} network */
function examples(campus, network) {
  const world = createWorldQuery(campus, mapDefinition(campus)?.mapRevision);
  return routes[campus].map(chain => {
    const waypoints = chain.split(' ');
    const draft = buildCustomNetworkRoute(campus, waypoints, network);
    assert.ok(draft.valid && draft.preview && draft.code, draft.error);
    const resolved = resolveRouteRef(draft.code, { networkFor: () => network, makeNetworkCourse });
    assert.ok(resolved && resolved.code === draft.code);
    const { event, code, layout } = resolved;
    assert.equal(Math.round(event.length), draft.totalLength);
    assert.deepEqual(event.gates.map(gate => gate.p), draft.preview.gates);
    const loop = waypoints[0] === waypoints.at(-1);
    assert.equal(draft.preview.loop, loop);
    if (campus === 'bloomsbury' && loop) {
      assert.ok(draft.totalLength > 8500 && draft.edges.length > 250 && code.length > 2048);
    } else if (campus === 'bloomsbury') {
      assert.equal(draft.edges.length, 34);
      assert.equal(event.gates.length, 8);
    }
    // Keep terrain differences separate from route coordinates and bridge rise.
    const ground = { spawn: world.courseGround(event, event.spawn)[1],
      gates: event.gates.map(gate => world.courseGround(event, gate.p, gate.rise, gate.f)[1]) };
    return { waypoints, loop, edges: draft.edges, code, layout, length: event.length,
      polyline: draft.polyline, gates: event.gates, approach: event.networkApproach, ground,
      reverseGates: deriveCourseVariant(event, { direction: 'reverse' }).gates,
      laps: loop ? [2, 3].flatMap(laps => ['forward','reverse'].map(direction =>
        ({laps,direction,gates:deriveCourseVariant(event,{laps,direction}).gates}))) : [] };
  });
}

/** @param {unknown} data */
function encode(data) {
  return JSON.stringify(data, (key, value) => {
    if (key === 'below' && value === Infinity) return 'Infinity'; // Open-ended turn band.
    assert.ok(typeof value !== 'number' || Number.isFinite(value), key);
    return value;
  }) + '\n';
}

/** @param {string} file @param {string} expected */
async function writeOrCheck(file, expected) {
  if (!check) return writeFile(file, expected);
  const raw = await readFile(file, 'utf8');
  if (raw === expected) return;
  let i = 0;
  while (raw[i] === expected[i]) i++;
  assert.fail(file + ' differs from source at character ' + i +
    ', expected ' + JSON.stringify(expected.slice(i, i + 40)) + ', got ' + JSON.stringify(raw.slice(i, i + 40)));
}
await checkHongKong();
if (!check) await mkdir(output, { recursive: true });
const exported = [];
for (const { id: campus, mapRevision, workshop } of mapDefinitions()) {
  const source = networkForCampus(campus, mapRevision);
  assert.equal(Boolean(source), Boolean(workshop), campus);
  if (!source) continue;
  assert.equal(source.revision, workshop?.revision);
  const data = snapshot(campus, source);
  const asset = encode(data);
  const restored = restore(JSON.parse(asset));
  for (const [id, outgoing] of source.edges) {
    assert.deepEqual(restored.edges.get(id).map(edge => edge.id), outgoing.map(edge => edge.id), id);
  }
  const cases = examples(campus, source);
  assert.deepEqual(JSON.parse(encode(examples(campus, restored))), JSON.parse(encode(cases)));
  const dir = join(root, 'assets/maps', campus);
  if (!check) await mkdir(dir, { recursive: true });
  await writeOrCheck(join(dir, 'workshop.json'), asset);
  await writeOrCheck(join(output, campus + '.json'), encode({ ...data, examples: cases }));
  exported.push(campus);
  console.log(check ? 'Checked' : 'Exported', campus, mapRevision, source.revision,
    restored.edges.size, 'nodes,', data.paths.length, 'paths,', data.edges.length, 'directed edges');
  for (const route of cases) {
    console.log(route.loop ? 'Loop' : 'Open', route.edges.length, 'edges,', route.length, 'm,', route.gates.length, 'gates');
  }
}
assert.deepEqual(exported.sort(), Object.keys(routes).sort());
