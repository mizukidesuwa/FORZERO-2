// node tools/activities/export.mjs [--check]
// Read survey data only. No browser state or save data is involved.
import assert from 'node:assert/strict';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import '../map-kit/src/world/bundled-maps.js';
import { ROAD_Y } from '../map-kit/src/core/math.js';
import { campusGeometry } from '../map-kit/src/data/campus-survey.js';
import { mapDefinitions } from '../map-kit/src/data/maps.js';
import { courseFrame } from '../map-kit/src/world/geometry.js';
import { getCampusProvider } from '../map-kit/src/world/registry.js';
import { coursesByCampus } from '../map-kit/src/world/scene-builder.js';

const root = resolve(import.meta.dirname, '../../assets/maps');
const check = process.argv[2] === '--check';
const fixture = process.argv[2] === '--write-reference';
assert.ok(!process.argv[2] || check || fixture);
const probes = [];
let rows = 0;

for (const {id,mapRevision} of mapDefinitions()) {
  const provider = getCampusProvider(id,mapRevision);
  const layout = provider.getRejoinLayout?.();
  const paths = layout ? [...layout.lines.filter(l => l.kind !== 'deck').map(l => l.path),
    ...layout.trails.map(t => t.path)] : (provider.getRejoinPaths?.() ?? provider.getReplayPaths());
  const header = Buffer.from('FZSP1:' + id + ':' + mapRevision + '\n');
  const records = [];
  const samples = [];
  function probe(x,y,z) {
    const {p,heading} = provider.nearestSafeRoad(x,z,y);
    samples.push([x,y,z,...p,heading]);
  }
  for (const event of coursesByCampus[id]) {
    const [x,,z] = event.spawn;
    probe(x,provider.rideElevation(x,z)+ROAD_Y,z);
    const [a,,b] = event.gates.at(-1).p;
    probe(a,provider.rideElevation(a,b)+ROAD_Y,b);
  }
  if (layout) for (const bore of layout.tunnels) {
    const [x,z] = bore.plan((bore.from+bore.to)/2,0);
    probe(x,ROAD_Y,z);
    probe(x,ROAD_Y-campusGeometry.tunnel.drop,z);
  }
  probes.push({id,samples});
  if (layout) {
    for (const path of paths) for (const {p,distance} of path.rows) records.push([...p,distance]);
  } else {
    for (const path of paths) for (const {distance} of path.rows) {
      const {p,f} = courseFrame(path,distance);
      const [x,,z] = p;
      const safe = !provider.rejoinUsesSpawns || provider.safeToRide(x,z);
      records.push([x,provider.rideElevation(x,z)+ROAD_Y,z,safe ? Math.atan2(f[2],f[0]) : 4]);
    }
  }
  const recovery = provider.rejoinUsesSpawns ? provider.getSpawnPoints() : [];
  const bytes = Buffer.alloc(header.length + 16 + (records.length+recovery.length)*32);
  let at = header.copy(bytes);
  at = bytes.writeDoubleLE(layout ? campusGeometry.tunnel.drop : 0,at);
  at = bytes.writeUInt32LE(records.length,at);
  at = bytes.writeUInt32LE(recovery.length,at);
  for (const row of [...records,...recovery.map(s => [...s.position,s.heading])])
    for (const value of row) {
      assert.ok(Number.isFinite(value));
      at = bytes.writeDoubleLE(value,at);
    }
  assert.equal(at,bytes.length);
  rows += records.length;
  const file = resolve(root,id,'rejoin.fzsp');
  if (check) assert.ok(bytes.equals(await readFile(file)),file);
  else if (!fixture) {
    await mkdir(resolve(root,id),{recursive:true});
    await writeFile(file,bytes);
  }
}
const file = new URL('./rejoin.json',import.meta.url);
if (fixture) await writeFile(file,'[\n' + probes.map(p => JSON.stringify(p)).join(',\n') + '\n]\n');
if (check) assert.deepEqual(JSON.parse(await readFile(file,'utf8')),JSON.parse(JSON.stringify(probes)));
console.log(probes.length + ' maps, ' + rows + ' safe path samples, ' +
  probes.reduce((n,p) => n+p.samples.length,0) + ' reference rejoin poses.');
