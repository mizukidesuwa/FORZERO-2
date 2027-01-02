import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { mapDefinition, mapDefinitions, supportsRouteSource } from '../src/data/maps.js';
import { Shape } from '../src/core/shape.js';
import { setActiveCampus } from '../src/core/state.js';
import { installHarbor } from './fixtures/harbor-map.mjs';
import { shundeLakeStyle } from '../src/data/map-assets.js';
import { campusGeometry, courtPlatform } from '../src/data/campus-survey.js';
import { localFrame } from '../src/world/assets/local-model.js';
import { colleges, houseNames, universityFurniture } from '../src/data/bloomsbury-university.js';
import { guihaiWalk, orchidIsland } from '../src/world/maps/shunde/layout.js';
import { summitCenter } from '../src/world/maps/shunde/overlook.js';
import { parkEdgesList, parkWaterPoly, pointInPoly2D, mountainUp, mountainDown,
  parkPath, pavilionWalk, shundeHighRiskShortcuts } from '../src/world/maps/shunde.js';
import { emitWaterBasin } from '../src/world/assets/index.js';
import { courseLayoutFingerprint } from '../src/race/route-layout.js';
import { readSeedCode } from '../src/race/seed-code.js';
import { makeSeedCourse } from './lib/route-probes.mjs';
import { createWorldQuery } from '../src/world/query.js';
import { getCampusProvider } from '../src/world/registry.js';
import { buildRidingScene, coursesByCampus } from '../src/world/scene-builder.js';
import { courseFrame, offsetVertex, scenery, street, treeSites, water } from '../src/world/geometry.js';

const fixture = new URL('./fixtures/map-regression.json', import.meta.url);
const selected = process.argv.slice(2);
if (selected.includes('harbor')) installHarbor();
const campuses = mapDefinitions().map(map => map.id);
const registered = JSON.parse(readFileSync(new URL('./fixtures/map-registration.json', import.meta.url), 'utf8'));
const terrainProbes = { shunde: [0, 168, -.18] };

function pathSnapshot(path) {
  return { length: path.length, width: path.width, rows: path.rows };
}

function courseSnapshot(event) {
  return {
    id: event.id, name: event.name, description: event.description, layout: courseLayoutFingerprint(event),
    path: pathSnapshot(event.path), gates: event.gates, spawn: event.spawn, heading: event.heading,
    elevation: event.elevation, stages: event.stages, flyover: event.flyover, cityAccess: event.cityAccess,
    revision: event.revision, oldKey: event.oldKey, recordKey: event.seed ? 'seed-race:' + event.seed : (mapDefinition(event.campus)?.recordPrefix ?? event.campus+':') + event.id,
    targetTimes: event.medalTimes, cuts: event.londonLines?.map(cut => [cut.from, cut.to, pathSnapshot(cut.path)]),
  };
}

function checkPlayingSurfaces(provider,query) {
  const layout=provider?.getRejoinLayout?.();
  for (const garden of layout?.gardens ?? []) {
    const {p}=localFrame(garden);
    const [left,right,back,front]=garden.board;
    // The gallery and planting must not occupy the playable terrace.
    for(let u=left+.25;u<right;u+=.5) for(let d=back+.25;d<front;d+=.5) {
      const [x,,z]=p(u,0,d);
      assert.equal(query.surfaceKindAt(x,z,true),'paved',garden.name+' paving');
      assert.ok(query.safeToRide(x,z,true,true) && !query.waterHazardAt(x,z),
        garden.name+' terrace blocked at '+[x,z]);
    }
  }
  if (!layout?.platforms) return;
  for (const site of layout.survey.lots) {
    if (site.form==='ball') assert.match(site.name,/足球/);
    if (site.form!=='courts') continue;
    const {contains,rx,rz,u,v,pitchX,pitchZ}=courtPlatform(site);
    const {across,rows,sport,rotate}=site.play;
    const {p}=localFrame(site);
    const label=site.name;
    assert.equal(sport,label.includes('网球')?'tennis':label.includes('排球')?'basketball-volleyball':'basketball',label);
    assert.ok(!treeSites.some(t=>contains(t.x,t.z)),label+' trunk on court');
    for(let i=0;i<=Math.ceil(rx);i++)for(let j=0;j<=Math.ceil(rz);j++) {
      const [x,,z]=p(u-rx+2*rx*i/Math.ceil(rx),0,v-rz+2*rz*j/Math.ceil(rz));
      assert.ok(!layout.paved(x,z,campusGeometry.walk),label+' crosses a road or footway');
    }
    for(let i=0;i<across;i++)for(let j=0;j<rows;j++) {
      const a=(i+.5-across/2)*pitchX,b=(j+.5-rows/2)*pitchZ;
      const net=sport==='tennis' || (sport==='basketball-volleyball' && i>=across-2);
      for (const offset of [4,-4,...net?[0]:[-15.15,15.15]]) {
        const [x,,z]=p(u+(rotate?b+offset:a),0,v+(rotate?-a:b+offset));
        assert.equal(query.surfaceKindAt(x,z,true),'paved',label+' ground');
        assert.equal(query.safeToRide(x,z,true,true),Math.abs(offset)===4,label+' net, support or playing area');
      }
    }
  }
}

function mapSnapshot(campus) {
  setActiveCampus(campus);
  buildRidingScene(campus);
  const query = createWorldQuery(campus);
  checkPlayingSurfaces(getCampusProvider(campus),query);
  if (campus === 'bloomsbury') {
    const provider = getCampusProvider(campus);
    const ids = new Set(provider.getBuildings().map(({block}) => block.id));
    for (const id of colleges.keys()) assert.ok(ids.has(id), 'University parcel missing: ' + id);
    for (const id of houseNames.keys()) assert.equal(colleges.get(id)?.kind, 'row', 'House plaque: ' + id);
    for (const {x,z,kind} of universityFurniture) {
      assert.ok(!query.safeToRide(x,z,true,true), 'Missing furniture footprint: ' + kind);
    }
    // Check the public approach against the actual fascia position, even
    // for combined parcels with more than one institutional entrance.
    const labels = provider.getCampusPlan().labels;
    for (const [name,x,z] of [
      ['Cruciform Building',-122.53,-31.09],['Lewis Building',-154.42,-111.98],
      ['Warburg Institute',190.19,60.68],['Slade Research Centre',205.39,78.30],
      ['SOAS',267.17,229.77],['Philips Building',287.29,149.38],['Birkbeck',171.36,234.25],
      ['UCL IOE · 20 Bedford Way',356.79,101.16],['IOE · Level 4',334.14,116.98],
    ]) {
      const matching = labels.filter(([title]) => title === name);
      assert.equal(matching.length,1,name);
      const [,u,v] = matching[0];
      assert.ok(Math.hypot(u-x,v-z)<5 && query.safeToRide(u,v,true,true), 'Door approach: ' + name);
    }
  }
  if (campus === 'whut') {
    // One point on each road edge, directly over the two bores. Check
    // both the scene index and the fallback for an independently held scene.
    for (const [x,z] of [[-41.167683,-88.032317],[-56.752317,-72.447683],[552.1,-480.715],[568.54,-493.045]]) {
      const ground = query.rideElevation(x,z);
      assert.ok(ground < -5 && query.flyoverAt(x,z) !== null);
      for (const q of [query, createWorldQuery(campus, null, {activeCampus:campus,indexedRoads:null,groundSurfaces:null,ridingObstacles:null})]) {
        assert.ok(q.deckBlocked(x,z,0) && !q.deckBlocked(x,z,ground), 'height-limited upper rail');
        assert.ok(q.safeToRide(x,z,true,true), 'lower carriageway remains open');
      }
    }
  }
  const probe = terrainProbes[campus] ?? registered[campus]?.terrain;
  assert.ok(probe, 'Missing rendered terrain probe: ' + campus);
  const [gx, gz, height] = probe;
  assert.ok(Math.abs(query.terrainMeshHeight(gx, gz) - height) < 1e-8, campus + ' indexes its rendered ground');
  const routes = coursesByCampus[campus];
  const roads = campus === 'shunde' ? [parkPath, pavilionWalk, mountainUp, mountainDown]
    : [...getCampusProvider(campus).getReplayPaths()];
  const collisionProbes = [];
  for (const path of roads) {
    for (let d = .21; d < path.length; d += 3.7) {
      const frame = courseFrame(path, d);
      for (const lane of [-1.05, -.72, 0, .72, 1.05]) {
        const [x, , z] = offsetVertex(frame, path.width * lane, 0);
        const y = query.rideElevation(x, z), heading = Math.atan2(frame.f[2], frame.f[0]);
        collisionProbes.push([
          query.safeToRide(x, z, true), query.surfaceKindAt(x, z, true), query.waterHazardAt(x, z),
          y, query.riderGrade([x, y, z], heading), query.flyoverAt(x, z),
        ]);
      }
    }
  }
  const seed = !supportsRouteSource(campus, 'seed') ? [] : ['326', 'W20261123'].map(code => {
    const event = makeSeedCourse(readSeedCode(code, campus), campus);
    assert.ok(event, campus + ' seed ' + code);
    return [courseSnapshot(event), event.environment];
  });
  return {
    digest: createHash('sha256').update(JSON.stringify({
      courses: routes.map(courseSnapshot), roads: roads.map(pathSnapshot), collisionProbes, seed,
    })).digest('hex'),
    routes: routes.length, roads: roads.length, probes: collisionProbes.length,
  };
}

function assertShundeBasin() {
  const water = new Shape();
  emitWaterBasin({bank:parkWaterPoly,...shundeLakeStyle},{water,opening:()=>0});
  const { vertices:v, indices } = water;
  const triangles=[];
  for(let i=0;i<indices.length;i+=3) {
    const tri = indices.slice(i,i+3).map(k => [v[11*k],v[11*k+2]]);
    const [[ax,az],[bx,bz],[cx,cz]] = tri;
    assert.ok((bz-az)*(cx-ax) > (bx-ax)*(cz-az), 'Non-degenerate upward lake surface');
    assert.ok(pointInPoly2D((ax+bx+cx)/3,(az+bz+cz)/3,parkWaterPoly), 'Water triangle inside physical shore');
    triangles.push(tri);
  }
  // Compare wet spans through the folds beside the gate and across the
  // entire basin. Summed lengths also detect duplicate, overlapping faces.
  function wetSpan(poly,z) {
    const cuts=[];
    for (let i=0;i<poly.length;i++) {
      const [x,a]=poly[i], [u,b]=poly[(i+1)%poly.length];
      if ((a>z)!==(b>z)) cuts.push(x+(u-x)*(z-a)/(b-a));
    }
    cuts.sort((a,b)=>a-b);
    let span=0;
    for(let i=1;i<cuts.length;i+=2) span+=cuts[i]-cuts[i-1];
    return span;
  }
  for (const z of [19.56,19.78,20.41,20.8,21.18,...Array.from({length:110},(_,i)=>i*2.8+.137)]) {
    const drawn=triangles.reduce((sum,tri)=>sum+wetSpan(tri,z),0);
    assert.ok(Math.abs(drawn-wetSpan(parkWaterPoly,z)) < 1e-6, 'Wet span at z='+z);
  }
}

function assertShundeParkExploration() {
  assertShundeBasin();
  const roots = [], tube = scenery.tube;
  scenery.tube = function (a, b, r1, r2, color, ...rest) {
    if (color === '#756750' && r1 === .15 && r2 === .07) roots.push(a);
    return tube.call(this, a, b, r1, r2, color, ...rest);
  };
  try { buildRidingScene('shunde'); } finally { scenery.tube = tube; }
  const query = createWorldQuery('shunde');
  assert.ok(roots.length > 200, 'Sample the full mountain forest');
  for (const [x, y, z] of roots) {
    assert.ok(Math.abs(query.terrainMeshHeight(x, z) - y - .13) < 1e-7, 'Trunk touches the rendered triangle');
    assert.ok(Math.hypot(x - summitCenter[0], z - summitCenter[2]) > 6.45);
  }
  const first = parkEdgesList[0].bank, last = parkEdgesList.at(-1).bank;
  assert.ok(Math.hypot(first[0]-last[0],first[2]-last[2]) < 1e-9, 'Closed water fan at the gate');
  const depths = new Map(), vertices = water.vertices;
  for (let i = 0; i < vertices.length; i += 11) {
    const key = vertices[i].toFixed(5) + ',' + vertices[i+2].toFixed(5);
    const depth = Math.hypot(vertices[i+9], vertices[i+10]);
    if (depths.has(key)) assert.equal(depths.get(key), depth, 'Continuous shallows across water strips');
    depths.set(key, depth);
  }
  for (const z of [40, 70, 105, 130]) assert.ok(query.waterHazardAt(-.05 * (z - 32), z));
  const approach = courseFrame(mountainUp, mountainUp.length - 7).p;
  for (let i = 0; i <= 20; i++) {
    const t = i / 20, x = approach[0] * (1-t) + summitCenter[0]*t, z = approach[2]*(1-t) + summitCenter[2]*t;
    assert.ok(query.safeToRide(x,z,true) && !query.cliffHazardAt(x,z,34), 'Open access from road to pavilion');
    assert.ok(Math.abs(query.rideElevation(x,z) - 34) < .002);
    assert.ok(Math.abs(query.terrainMeshHeight(x,z) - (34 - .185)) < .05);
  }
  const path = guihaiWalk.rows.filter((_, i, rows) => i % 8 === 0 || i === rows.length-1).map(row => row.p);
  for (const [x,,z] of path) assert.ok(query.safeToRide(x,z,true) && query.surfaceKindAt(x,z) === 'paved', 'Clear gallery path');
  assert.ok(!query.waterHazardAt(...orchidIsland) && query.waterHazardAt(orchidIsland[0]-14,orchidIsland[1]));
  console.log('Shunde park: ' + roots.length + ' grounded mountain trees, closed lake mesh, summit and garden approaches.');
}

function assertShundeGatePassage() {
  setActiveCampus('shunde');
  buildRidingScene('shunde');
  const query = createWorldQuery('shunde');
  for (const z of [-8, -7, -6, -5, 0, 5, 6, 7, 8, 18, 19, 20]) {
    assert.ok(query.safeToRide(0, z, true), 'Shunfengshan gate center opening');
  }
  assert.ok(query.safeToRide(1.2, 7, true), 'Shunfengshan gate inner clearance');
  assert.equal(query.safeToRide(2, 7, true), false, 'Shunfengshan gate pillar remains solid');
}

function assertShundeShortcutTransitions() {
  const query = createWorldQuery('shunde');
  for (const cut of shundeHighRiskShortcuts) {
    const path = street(cut.points, cut.width);
    for (let distance = .2; distance < path.length - .2; distance += .5) {
      const frame = courseFrame(path, distance);
      const [x, , z] = frame.p;
      assert.ok(query.safeToRide(x,z,true) && !query.waterHazardAt(x,z),cut.name+' at '+distance);
    }
  }
}

function assertPavilionWaterReturn() {
  setActiveCampus('shunde');
  buildRidingScene('shunde');
  const query = createWorldQuery('shunde');
  const path = pavilionWalk;
  const middle = courseFrame(path, path.length / 2);
  const [x, , z] = offsetVertex(middle, path.width - .18, 0);
  const [wx, , wz] = offsetVertex(middle, path.width + .25, 0);
  assert.ok(query.safeToRide(x, z, true));
  assert.ok(query.waterHazardAt(wx, wz));
}

const baseline = { ...JSON.parse(readFileSync(fixture, 'utf8')),
  ...JSON.parse(readFileSync(new URL('./fixtures/map-registered-regression.json', import.meta.url), 'utf8')) };
const results = Object.fromEntries((selected.length ? selected : campuses).map(campus => {
  assert.ok(campuses.includes(campus), 'Unknown map: ' + campus);
  assert.ok(baseline[campus], 'Missing map regression baseline: ' + campus);
  return [campus, mapSnapshot(campus)];
}));

for (const [campus, actual] of Object.entries(results)) {
  const {ghost,...geometry} = baseline[campus];
  assert.deepEqual(actual, geometry, campus);
  const event=coursesByCampus[campus].find(e=>e.id===ghost.course.id);
  assert.equal(courseLayoutFingerprint(event),ghost.course.layout);
  const {time,splits,samples}=event.benchmark;
  assert.equal(time,ghost.run.time);
  assert.deepEqual(splits,ghost.run.splits);
  assert.equal(JSON.stringify([samples[0],samples[samples.length>>1],samples.at(-1)]),JSON.stringify(ghost.run.samples));
  console.log(campus,actual.routes,'courses',actual.probes,'geometry probes');
}

if (Object.hasOwn(results,'shunde')) {
  assertShundeParkExploration();
  assertPavilionWaterReturn();
  assertShundeGatePassage();
  assertShundeShortcutTransitions();
}
