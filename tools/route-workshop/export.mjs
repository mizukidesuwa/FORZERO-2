// @ts-check
// node tools/route-workshop/export.mjs [--check]
import assert from 'node:assert/strict';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import '../../../FORZERO-6/src/world/bundled-maps.js';
import { mapDefinition, mapDefinitions } from '../../../FORZERO-6/src/data/maps.js';
import { routeRules, workshopGates } from '../../../FORZERO-6/src/data/routes.js';
import { buildCustomNetworkRoute } from '../../../FORZERO-6/src/world/route-builder.js';
import { resolveRouteRef } from '../../../FORZERO-6/src/world/route-resolver.js';
import { makeNetworkCourse, networkForCampus } from '../../../FORZERO-6/src/world/seed-courses.js';
import { getCampusProvider } from '../../../FORZERO-6/src/world/registry.js';
import { validateMapPackage } from '../../../FORZERO-6/src/world/map-package-format.js';

const root = resolve(import.meta.dirname, '../..');
const output = join(root, 'build/route-workshop');
const campus = 'bloomsbury';
const file = join(output, campus + '.json');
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
 * @param {ReturnType<typeof networkForCampus>} network */
function snapshot(network) {
  const { revision, minimum, maximum, approach, points, endpoints } = network;
  const paths = [];
  const indices = new Map();
  const edges = [];
  for (const id of network.edgeIds) {
    const original = network.edgeById(id);
    const { path, ...edge } = original;
    if (!indices.has(path)) indices.set(path, paths.push(path) - 1);
    edges.push({ ...edge, pathIndex: indices.get(path), reverse: network.edgeById(id, -1).id,
      gateHalfWidth: network.gateHalfWidth(original) });
  }
  return {
    campus, mapRevision: mapDefinition(campus)?.mapRevision, revision, minimum, maximum, approach,
    routeRules, workshopGates, points, endpoints, paths, edges,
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
  };
}

// Original workshop regression cases from FORZERO-6/scripts/verify-route-builder-chase.mjs.
const routes = [
  ['-262,236.5', '295,437.8'],
  '-551.7,876.8 -727.5,10.2 741.2,-751.2 1500.3,648 182.6,843.8 557,102.4 -551.7,876.8'.split(' '),
];

/** @param {ReturnType<typeof networkForCampus>} network */
function examples(network) {
  return routes.map(waypoints => {
    const draft = buildCustomNetworkRoute(campus, waypoints, network);
    assert.ok(draft.valid && draft.preview && draft.code, draft.error);
    const resolved = resolveRouteRef(draft.code, { networkFor: () => network, makeNetworkCourse });
    assert.ok(resolved && resolved.code === draft.code);
    const { event, code, layout } = resolved;
    assert.equal(Math.round(event.length), draft.totalLength);
    assert.deepEqual(event.gates.map(gate => gate.p), draft.preview.gates);
    const loop = waypoints[0] === waypoints.at(-1);
    assert.equal(draft.preview.loop, loop);
    if (loop) {
      assert.ok(draft.totalLength > 8500 && draft.edges.length > 250 && code.length > 2048);
    } else {
      assert.equal(draft.edges.length, 34);
      assert.equal(event.gates.length, 8);
    }
    return { waypoints, loop, edges: draft.edges, code, layout, length: event.length,
      polyline: draft.polyline, gates: event.gates, approach: event.networkApproach };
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

await checkHongKong();
for (const map of mapDefinitions()) {
  const graph = networkForCampus(map.id, map.mapRevision);
  assert.equal(Boolean(graph), Boolean(map.workshop), map.id);
  if (graph) {
    assert.equal(graph.revision, map.workshop?.revision);
    console.log(map.id, map.mapRevision, graph.revision, graph.edgeIds.length, 'directed edges');
  }
}
const source = networkForCampus(campus);
const expected = encode({ ...snapshot(source), examples: examples(source) });
const raw = check ? await readFile(file, 'utf8') : expected;
if (raw !== expected) {
  let i = 0;
  while (raw[i] === expected[i]) i++;
  assert.fail(file + ' differs from source at character ' + i +
    ', expected ' + JSON.stringify(expected.slice(i, i + 40)) + ', got ' + JSON.stringify(raw.slice(i, i + 40)));
}
const data = JSON.parse(raw);
const restored = restore(data);
for (const [id, outgoing] of source.edges) {
  assert.deepEqual(restored.edges.get(id).map(edge => edge.id), outgoing.map(edge => edge.id), id);
}
assert.deepEqual(JSON.parse(encode(examples(restored))), data.examples);
if (!check) {
  await mkdir(output, { recursive: true });
  await writeFile(file, raw);
}
console.log(check ? 'Checked' : 'Exported', file, restored.edges.size, 'nodes,', data.paths.length, 'paths');
for (const route of data.examples) {
  console.log(route.loop ? 'Loop' : 'Open', route.edges.length, 'edges,', route.length, 'm,', route.gates.length, 'gates');
}
