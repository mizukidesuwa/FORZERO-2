import { guihaiWalk, orchidIsland } from '../src/world/maps/shunde/layout.js';
import { summitCenter } from '../src/world/maps/shunde/overlook.js';
import { parkEdgesList, parkWaterPoly, pointInPoly2D } from '../src/world/maps/shunde.js';
import { emitWaterBasin } from '../src/world/assets/index.js';
import { uclBuildings, uclBounds } from '../src/world/maps/ucl.js';
import { entrances } from '../src/world/maps/szu/entrances.js';
import { indexSurfaceTriangles } from '../src/world/mesh-surface.js';
import { facadeOf, lotPoint } from '../src/world/geometry.js';
import { frontageMaterial, londonBoundaryRail, shundeLakeStyle } from '../src/data/map-assets.js';
import assert from 'node:assert/strict';
import { verifyCycleCrossing, rideStreetWaypoints } from './lib/verify-cycle-crossing.mjs';
import { baishiBridge } from '../src/world/maps/szu/terrain.js';
import { szuStreetRenewal, szuWestMedian, uclCourts } from '../src/data/map-assets.js';
import { streetTreeBedStyle } from '../src/data/map-authoring.js';
import { createHash } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { alternateCamera } from '../src/data/interface.js';
import { rideCamera } from '../src/render/ride-camera.js';
import * as game from '../src/test-exports.js';
import { mapDefinitions, supportsRouteSource } from '../src/data/maps.js';
import { installHarbor } from './fixtures/harbor-map.mjs';
import { driveFixedCourse } from './lib/drive-fixed-course.mjs';
import { rideCourse } from './lib/drive-course.mjs';
import { getCourseVariant } from '../src/race/course-variants.js';
import { courseLayoutFingerprint } from '../src/race/route-layout.js';

const fixture = new URL('./fixtures/map-regression.json', import.meta.url);
const selected = process.argv.slice(2);
if (selected.includes('harbor')) installHarbor();
const campuses = mapDefinitions().map(map => map.id);
const drive = { gas: true, brake: false, left: false, right: false, sprint: false };
const registered = JSON.parse(readFileSync(new URL('./fixtures/map-registration.json', import.meta.url), 'utf8'));
const terrainProbes = { szu: [32, 140, 4.9877], ucl: [0, 0, -.021], shunde: [0, 168, -.18] };

function driveFrom(query, spawn, heading, exploring = false) {
  const rider = game.makeCyclist({ campus: query.campus, spawn, heading }, game.stockBike, 'ebike', null, query);
  rider.speed = 12;
  game.moveCyclist(rider, drive, game.PHYSICS_STEP, exploring, null, null, [], query);
  return rider;
}

function pathSnapshot(path) {
  return { length: path.length, width: path.width, rows: path.rows };
}

function courseSnapshot(event) {
  return {
    id: event.id, name: event.name, description: event.description, layout: game.ghostCourseKey(event),
    path: pathSnapshot(event.path), gates: event.gates, spawn: event.spawn, heading: event.heading,
    elevation: event.elevation, stages: event.stages, flyover: event.flyover, cityAccess: event.cityAccess,
    revision: event.revision, oldKey: event.oldKey, recordKey: game.recordKey(event),
    targetTimes: event.medalTimes, cuts: event.londonLines?.map(cut => [cut.from, cut.to, pathSnapshot(cut.path)]),
  };
}

function mapSnapshot(campus) {
  game.setActiveCampus(campus);
  game.buildRidingScene(campus);
  const query = game.createWorldQuery(campus);
  if (campus === 'whut') {
    // One point on each road edge, directly over the two bores. Check
    // both the scene index and the fallback for an independently held scene.
    for (const [x,z] of [[-41.167683,-88.032317],[-56.752317,-72.447683],[552.1,-480.715],[568.54,-493.045]]) {
      const ground = query.rideElevation(x,z);
      assert.ok(ground < -5 && query.flyoverAt(x,z) !== null);
      for (const q of [query, game.createWorldQuery(campus, null, {activeCampus:campus,indexedRoads:null,groundSurfaces:null,ridingObstacles:null})]) {
        assert.ok(q.deckBlocked(x,z,0) && !q.deckBlocked(x,z,ground), 'height-limited upper rail');
        assert.ok(q.safeToRide(x,z,true,true), 'lower carriageway remains open');
      }
    }
  }
  const probe = terrainProbes[campus] ?? registered[campus]?.terrain;
  assert.ok(probe, 'Missing rendered terrain probe: ' + campus);
  const [gx, gz, height] = probe;
  assert.ok(Math.abs(query.terrainMeshHeight(gx, gz) - height) < 1e-8, campus + ' indexes its rendered ground');
  assertFirstPersonEyeHeight(campus);
  const routes = game.coursesByCampus[campus];
  const roads = campus === 'szu' ? [...game.roads, ...game.cityRoads.keys()]
    : campus === 'ucl' ? game.uclWays.map(way => way.path)
      : campus === 'shunde' ? [game.parkPath, game.pavilionWalk, game.mountainUp, game.mountainDown]
        : [...game.getCampusProvider(campus).getReplayPaths()];
  const collisionProbes = [];
  for (const path of roads) {
    for (let d = .21; d < path.length; d += 3.7) {
      const frame = game.courseFrame(path, d);
      for (const lane of [-1.05, -.72, 0, .72, 1.05]) {
        const [x, , z] = game.offsetVertex(frame, path.width * lane, 0);
        const y = query.rideElevation(x, z), heading = Math.atan2(frame.f[2], frame.f[0]);
        collisionProbes.push([
          query.safeToRide(x, z, true), query.surfaceKindAt(x, z, true), query.waterHazardAt(x, z),
          y, query.riderGrade([x, y, z], heading), query.flyoverAt(x, z),
        ]);
      }
    }
  }
  const seed = !supportsRouteSource(campus, 'seed') ? [] : ['326', 'W20261123'].map(code => {
    const event = game.makeSeedCourse(game.readSeedCode(code, campus), campus);
    assert.ok(event, campus + ' seed ' + code);
    return [courseSnapshot(event), event.environment];
  });
  const route = routes.find(event => event.id === { szu: 'ring', ucl: 'alleyway-slalom' }[campus]) ?? routes[0];
  const { time, splits, samples } = route.benchmark;
  const ghost = JSON.parse(JSON.stringify(game.makeGhostFile(route, {
    vehicle: 'bike', time, splits, samples: [samples[0], samples[samples.length >> 1], samples.at(-1)],
  }, { name: 'map-regression', paint: 'classic' })));
  return {
    digest: createHash('sha256').update(JSON.stringify({
      courses: routes.map(courseSnapshot), roads: roads.map(pathSnapshot), collisionProbes, seed,
    })).digest('hex'),
    routes: routes.length, roads: roads.length, probes: collisionProbes.length, ghost,
  };
}

function assertShundeBasin() {
  const water = new game.Shape();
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
  const roots = [], tube = game.scenery.tube;
  game.scenery.tube = function (a, b, r1, r2, color, ...rest) {
    if (color === '#756750' && r1 === .15 && r2 === .07) roots.push(a);
    return tube.call(this, a, b, r1, r2, color, ...rest);
  };
  try { game.buildRidingScene('shunde'); } finally { game.scenery.tube = tube; }
  const query = game.createWorldQuery('shunde'), event = game.coursesByCampus.shunde[0];
  assert.ok(roots.length > 200, 'Sample the full mountain forest');
  for (const [x, y, z] of roots) {
    assert.ok(Math.abs(query.terrainMeshHeight(x, z) - y - .13) < 1e-7, 'Trunk touches the rendered triangle');
    assert.ok(Math.hypot(x - summitCenter[0], z - summitCenter[2]) > 6.45);
  }
  const first = parkEdgesList[0].bank, last = parkEdgesList.at(-1).bank;
  assert.ok(Math.hypot(first[0]-last[0],first[2]-last[2]) < 1e-9, 'Closed water fan at the gate');
  const depths = new Map(), vertices = game.water.vertices;
  for (let i = 0; i < vertices.length; i += 11) {
    const key = vertices[i].toFixed(5) + ',' + vertices[i+2].toFixed(5);
    const depth = Math.hypot(vertices[i+9], vertices[i+10]);
    if (depths.has(key)) assert.equal(depths.get(key), depth, 'Continuous shallows across water strips');
    depths.set(key, depth);
  }
  for (const z of [40, 70, 105, 130]) assert.ok(query.waterHazardAt(-.05 * (z - 32), z));
  const approach = game.courseFrame(game.mountainUp, game.mountainUp.length - 7).p;
  for (let i = 0; i <= 20; i++) {
    const t = i / 20, x = approach[0] * (1-t) + summitCenter[0]*t, z = approach[2]*(1-t) + summitCenter[2]*t;
    assert.ok(query.safeToRide(x,z,true) && !query.cliffHazardAt(x,z,34), 'Open access from road to pavilion');
    assert.ok(Math.abs(query.rideElevation(x,z) - 34) < .002);
    assert.ok(Math.abs(query.terrainMeshHeight(x,z) - (34 - .185)) < .05);
  }
  const path = guihaiWalk.rows.filter((_, i, rows) => i % 8 === 0 || i === rows.length-1).map(row => row.p);
  for (const [x,,z] of path) assert.ok(query.safeToRide(x,z,true) && query.surfaceKindAt(x,z) === 'paved', 'Clear gallery path');
  for (const points of [[approach,summitCenter],path]) {
    for (const run of [points,[...points].reverse()]) rideStreetWaypoints(run,query,event,'Shunde park detour');
  }
  assert.ok(!query.waterHazardAt(...orchidIsland) && query.waterHazardAt(orchidIsland[0]-14,orchidIsland[1]));
  console.log('Shunde park: ' + roots.length + ' grounded mountain trees, closed lake mesh, summit and garden ridden both ways.');
}

function assertFirstPersonEyeHeight(campus) {
  const { arrival, heading } = game.campuses[campus];
  for (const [vehicle, expectedHeight] of Object.entries({ bike: 1.78, ebike: 1.72, trail: 1.82, chair: 1.42 })) {
    const rider = { position: arrival, heading, vehicle, speed: 0 };
    for (const aspect of [16 / 9, 9 / 16]) {
      const camera = rideCamera({ phase: 'free', rider }, aspect, null, 1 / 60, 'first', true);
      assert.ok(Math.abs(camera.eye[1] - arrival[1] - expectedHeight) < 1e-8, `${campus} ${vehicle} first-person eye height`);
    }
  }
}

function assertFlyoverSeams() {
  game.setActiveCampus('szu');
  game.buildRidingScene('szu');
  const query = game.createWorldQuery('szu');
  const { path, from, to, crossing } = game.flyover;
  const deck = distance => {
    const [x, , z] = game.along(path, distance);
    assert.ok(query.safeToRide(x, z, true));
    return query.flyoverAt(x, z);
  };
  assert.equal(deck(crossing), 6.82);
  assert.equal(deck(from + .05), deck(to - .05));
  assert.ok(Math.abs(deck(from + .05) - game.CITY_ASPHALT) < .001);
  assert.ok(Math.abs(deck(to - .05) - game.CITY_ASPHALT) < .001);
  for (const distance of [from - .04, crossing, to - .04]) {
    const frame = game.courseFrame(path, distance);
    const [x, , z] = frame.p, heading = Math.atan2(frame.f[2], frame.f[0]);
    const surface = (query.flyoverAt(x, z) ?? game.CITY_ASPHALT) + .006;
    const rider = driveFrom(query, [x, surface, z], heading, true);
    assert.ok(rider.travel > .08 && !rider.hazard, 'rider continues across the flyover');
    if (distance === crossing) {
      assert.ok(Math.abs(rider.position[1] - surface) < .001, 'flyover height');
      const underneath = driveFrom(query, [x, game.ROAD_Y, z], heading, true);
      assert.ok(underneath.travel > .08 && underneath.position[1] < .1, 'road beneath the flyover stays on ground');
    }
  }
}

function assertEntranceSurfaces(query) {
  assert.deepEqual(entrances.map(g=>g.name).sort(),
    ['立德门','立志门','立功门','立言门','立业门','立心门','致和门','致远门','致新门','致诚门','致恒门'].sort());
  const index = indexSurfaceTriangles(game.road, 0, game.road.indices.length);
  indexSurfaceTriangles(game.pavement, 0, game.pavement.indices.length, { index, upwardOnly:true });
  // Count interiors, not shared triangle edges. Two faces at one sample would
  // expose asphalt/paving overlap even when the higher face hides it at rest.
  function groundLayers(x,z) {
    let layers=0;
    for (const face of index.cells.get(game.streetCell(x,z)) ?? []) {
      const dx=x-face.x, dz=z-face.z;
      const u=(dx*face.ez-dz*face.ex)*face.inverse;
      const v=(face.dx*dz-face.dz*dx)*face.inverse;
      if (u>1e-8 && v>1e-8 && u+v<1-1e-8) layers++;
    }
    return layers;
  }
  for (const {name,frame,walk} of entrances) {
    for (const u of name==='立德门' ? [-4,4] : [-1,1]) {
      const [inside,outside]=walk ?? [5,5];
      for (let v=-inside;v<=outside;v+=.25) {
        const [x,,z]=lotPoint(frame,u,0,v);
        assert.ok(query.safeToRide(x,z) && query.surfaceAt(x,z), name+' approach at '+[u,v]);
        // Offset towards the threshold so a probe on the last paving edge
        // lies inside its triangle even at a rotated gate.
        const [px,,pz]=lotPoint(frame,u+.0123,0,v+(v>0?-.0178:.0178));
        assert.equal(groundLayers(px,pz),1,name+' continuous paving at '+[u,v]);
      }
    }
  }
  const west=entrances.find(e=>e.name==='立德门');
  const [x,,z]=lotPoint(west.frame,0,0,3.66);
  assert.ok(!query.safeToRide(x,z), 'Lide inscription separates the two lanes');
  for (const [x,z] of [[-101.93,7.89],[-106.48,11.75],[-106.7,15.85]])
    assert.ok(query.safeToRide(x,z,true),'West gate stays outside approach at '+[x,z]);
  assert.ok(!query.safeToRide(-103.21,8.33,true),'Original outer shoulder at the ring start stays solid');
  // The separator must block side crossings without consuming a traffic
  // lane or obstructing the western ring and teaching drive.
  for (const [i,[z,l,r]] of szuWestMedian.sections.entries()) {
    if (!i) continue;
    const [az,al,ar]=szuWestMedian.sections[i-1];
    for (let t=.1;t<1;t+=.2)
      assert.ok(!query.safeToRide(((al+ar)*(1-t)+(l+r)*t)/2, az+(z-az)*t, true),'Median continuity');
  }
  for (const path of [game.westToNorth,game.teachingConnector,game.openStreets[0].path]) {
    for (let d=0;d<path.length;d+=.3) {
      const frame=game.courseFrame(path,d);
      if(frame.p[2]<-121||frame.p[2]>7||frame.p[0]>-97) continue;
      for(const u of [-.72,0,.72]) {
        const [x,,z]=game.offsetVertex(frame,u*path.width,0);
        assert.ok(query.safeToRide(x,z,true) && query.surfaceAt(x,z,true),'West lane clearance at '+[x,z]);
      }
    }
  }
  for (let z=-95.81;z<-60;z+=.41) for (let x=-115.82;x<-111.5;x+=.31)
    assert.ok(groundLayers(x,z)<=1,'Nanhai merge overlap at '+[x,z]);
}

function assertSzuOpenGround() {
  game.setActiveCampus('szu');
  game.buildRidingScene('szu');
  const query = game.createWorldQuery('szu');
  assertEntranceSurfaces(query);
  assert.ok(query.safeToRide(104, -261) && !query.surfaceAt(104, -261));
  assert.ok(query.safeToRide(game.parkX + 22, game.parkZ + 30));
  assert.equal(query.surfaceAt(game.parkX + 22, game.parkZ + 30), false);
  assert.ok(query.safeToRide(-54, -222.2) && query.safeToRide(-54, -223.9));
  assert.equal(query.safeToRide(-54, -223), false, 'north wall must have a fixture');
  assert.ok(query.safeToRide(-98.7, 13.1) && query.safeToRide(-99.6, 9.6));
  for (const { xy: [x, z], facing: [fx, , fz], name } of [...game.campusGates, ...game.canghaiGates]) {
    const lanes = Array.from({ length: 49 }, (_, i) => -6 + i * .25);
    assert.ok(lanes.some(u => [-2, -1, 0, 1, 2, 3, 4].every(v =>
      query.safeToRide(x + fx * v + fz * u, z + fz * v - fx * u))), name + ' should have a rideable apron in campus races');
  }
}

function assertLondonTraffic() {
  game.setActiveCampus('ucl');
  game.buildRidingScene('ucl');
  const { cityVehicles } = game;
  assert.deepEqual(new Set(cityVehicles.map(actor => actor.kind)), new Set(['cab', 'bus']));
  assert.equal(new Set(cityVehicles.map(actor => actor.path)).size, 6);
  const { spawn, heading } = game.coursesByCampus.ucl[0];
  const stage = mode => game.makeTrafficFormation(cityVehicles, mode, '2.1-regression', spawn, 3, heading);
  const sparse = stage('sparse'), full = stage('standard');
  assert.equal(stage('off').length, 0);
  assert.ok(sparse.length > 0 && full.length > sparse.length);
  assert.deepEqual(full, stage('standard'));
  for (const path of new Set(full.map(actor => actor.path))) {
    assert.ok(full.filter(actor => actor.path === path && actor.kind === 'bus').length <= 1);
  }
  for (const actor of full) for (let time = -3; time <= 2; time += .125) {
    const pose = game.trafficPosition(actor, time);
    if (!pose) continue;
    const dx = pose.point[0] - spawn[0], dz = pose.point[2] - spawn[2];
    const distance = Math.hypot(dx, dz);
    assert.ok(distance >= 28, 'UCL starting buffer');
    if (time === -3 && distance < actor.formation.sightDistance) {
      assert.ok(dx * Math.cos(heading) + dz * Math.sin(heading) <= distance * actor.formation.sightDot);
    }
  }
  const paths = new Map(cityVehicles.map(actor => [actor.path, actor]));
  assert.equal([...paths.values()].filter(actor => actor.loop).length, 1);
  for (const actor of paths.values()) {
    assert.ok(actor.lodModel.indices.length < actor.model.indices.length / 2);
    for (const direction of [-1, 1]) {
      const cycle = { ...actor, start: direction === 1 ? 0 : actor.path.length, direction };
      const seconds = actor.path.length / actor.speed;
      if (actor.loop) {
        const before = game.trafficPosition(cycle, seconds - .001);
        const after = game.trafficPosition(cycle, seconds + .001);
        assert.ok(game.length(game.subtract(before.point, after.point)) < .2, 'closed-loop seam');
      } else {
        const entry = game.trafficPosition(cycle, .1);
        const exit = game.trafficPosition(cycle, seconds - .1);
        assert.ok(entry.opacity > 0 && entry.opacity < actor.collisionOpacity);
        assert.ok(exit.opacity > 0 && exit.opacity < actor.collisionOpacity);
        assert.equal(game.trafficPosition(cycle, seconds + .2), null, 'off-road reentry interval');
        assert.ok(game.trafficPosition(cycle, seconds + actor.reentryDistance / actor.speed + .1).opacity < actor.collisionOpacity);
      }
    }
  }
}

function assertStudentPassage() {
  game.setActiveCampus('ucl');
  game.buildRidingScene('ucl');
  const query = game.createWorldQuery('ucl');
  for (let x=11;x<=47;x+=.5) for (const z of [-3,0,3])
    assert.ok(query.safeToRide(x,z) && query.surfaceAt(x,z),'Main Quad axis at '+[x,z]);
  for (const [x,z] of [...uclCourts.quad.trees,...uclCourts.quad.cafe]) for (const side of [-1,1])
    assert.ok(!query.safeToRide(x,side*z),'Main Quad seating is solid');
  for (const [x,z] of [...uclCourts.garden.cherries,uclCourts.garden.monument])
    assert.ok(!query.safeToRide(x,z),'Garden planting and monument are solid');
  for (let z=29;z<=51;z+=.5)
    assert.ok(query.safeToRide(91,z) && query.surfaceAt(91,z),'Garden walk at '+z);
  for (let x=79;x<=91;x+=.5)
    assert.ok(query.safeToRide(x,42.5) && query.surfaceAt(x,42.5),'Garden cross path at '+x);
  const { path } = game.uclWays.find(way => way.id === 'studentPassage');
  for (let d = .19; d < path.length; d += .61) {
    const frame = game.courseFrame(path, d);
    for (const lane of [-.87, 0, .87]) {
      const [x, , z] = game.offsetVertex(frame, path.width * lane, 0);
      assert.ok(query.safeToRide(x, z) && query.surfaceAt(x, z), 'UCL Student Centre passage');
    }
  }
}

function assertShundeGatePassage() {
  game.setActiveCampus('shunde');
  game.buildRidingScene('shunde');
  const query = game.createWorldQuery('shunde');
  for (const z of [-8, -7, -6, -5, 0, 5, 6, 7, 8, 18, 19, 20]) {
    assert.ok(query.safeToRide(0, z, true), 'Shunfengshan gate center opening');
  }
  assert.ok(query.safeToRide(1.2, 7, true), 'Shunfengshan gate inner clearance');
  assert.equal(query.safeToRide(2, 7, true), false, 'Shunfengshan gate pillar remains solid');
}

function assertShundeShortcutTransitions() {
  const query = game.createWorldQuery('shunde');
  for (const cut of game.shundeHighRiskShortcuts) {
    const path = game.street(cut.points, cut.width);
    for (let distance = .2; distance < path.length - .2; distance += .5) {
      const frame = game.courseFrame(path, distance);
      const [x, , z] = frame.p;
      const heading = Math.atan2(frame.f[2], frame.f[0]);
      for (const direction of [heading, heading + Math.PI]) {
        const rider = driveFrom(query, [x, game.ROAD_Y, z], direction);
        const advance = (rider.position[0] - x) * Math.cos(direction) + (rider.position[2] - z) * Math.sin(direction);
        assert.ok(advance > .08 && !rider.hazard, `${cut.name} at ${distance.toFixed(1)} m`);
      }
    }
  }
}

function assertPavilionWaterReturn() {
  game.setActiveCampus('shunde');
  game.buildRidingScene('shunde');
  const query = game.createWorldQuery('shunde');
  const path = game.pavilionWalk;
  const middle = game.courseFrame(path, path.length / 2);
  const [x, , z] = game.offsetVertex(middle, path.width - .18, 0);
  const [wx, , wz] = game.offsetVertex(middle, path.width + .25, 0);
  assert.ok(query.safeToRide(x, z, true));
  assert.ok(query.waterHazardAt(wx, wz));
  const trial = new game.TimeTrial(game.parkCourse, game.stockBike, 'bike', query);
  Object.assign(trial.rider, {
    position: [x, query.rideElevation(x, z) + game.ROAD_Y, z],
    heading: Math.atan2(middle.side[2], middle.side[0]), speed: 4,
  });
  for (let i = 0; i < 60 && !trial.freeHazardNotice; i++) trial.step(drive);
  assert.match(trial.freeHazardNotice?.text ?? '', /落水/);
  assert.equal(trial.interpolatedRiderPose(), trial.rider, 'recovery resets the rendered rider immediately');
  const [returnedX, , returnedZ] = trial.rider.position;
  assert.ok(query.surfaceAt(returnedX, returnedZ) && !query.waterHazardAt(returnedX, returnedZ));
}

function assertShundeCliffApproach() {
  const query = game.createWorldQuery('shunde');
  // Foot of the lower Shenbu descent shoulder.
  const x = 227.617, z = -13.608, heading = 2.117489460348395;
  const y = query.rideElevation(x, z) + game.ROAD_Y;
  assert.ok(query.safeToRide(x, z, true));
  const brake = { ...drive, gas: false, brake: true };
  for (const vehicle of ['bike', 'ebike', 'trail', 'chair']) {
    const trial = new game.TimeTrial(game.parkCourse, game.stockBike, vehicle, query);
    Object.assign(trial.rider, { position: [x, y, z], heading, speed: 8, paved: false });
    for (let tick = 0; tick < 50; tick++) {
      trial.step(drive);
      assert.equal(trial.freeHazardNotice, null, vehicle + ' does not rejoin on top of the cliff');
      assert.ok(trial.rider.position[1] < y + .2, vehicle + ' stays below the cliff');
    }
    const before = trial.rider.position.slice();
    for (let tick = 0; tick < 90; tick++) trial.step(brake);
    const [dx, , dz] = game.subtract(trial.rider.position, before);
    assert.ok(dx * Math.cos(heading) + dz * Math.sin(heading) < -.25, vehicle + ' can back away from the cliff');
  }
}

function assertShundeCliffDrop() {
  const query = game.createWorldQuery('shunde');
  const path = game.mountainUp, frame = game.courseFrame(path, 82.5);
  const [x, , z] = game.offsetVertex(frame, -(path.width + 4.12), 0);
  const heading = Math.atan2(-frame.side[2], -frame.side[0]);
  const trial = new game.TimeTrial(game.mountainCourses[0], game.stockBike, 'bike', query);
  trial.start();
  for (let tick = 0; tick < game.COUNTDOWN_TICKS; tick++) trial.step({ ...drive, gas: false });
  assert.equal(trial.phase, 'race');
  trial.nextGate = 1;
  trial.routeAnchor = game.pointDistance(trial.event.path, [x, z]);
  Object.assign(trial.rider, {
    position: [x, query.rideElevation(x, z) + game.ROAD_Y, z], heading, speed: 12, paved: false,
  });
  trial.step(drive);
  assert.equal(trial.rejoinReason, '冲出山路');
  assert.equal(trial.elapsed, game.REJOIN_MS);
  assert.equal(trial.nextGate, 1, 'recovery does not advance race checkpoints');
}

function assertShundeRenderedBank() {
  const query = game.createWorldQuery('shunde');
  const frame = game.courseFrame(game.mountainUp, 221.5);
  const [x, , z] = game.offsetVertex(frame, -6.38, 0);
  const [insideX, , insideZ] = game.offsetVertex(frame, -7.55, 0);
  assert.ok(query.safeToRide(insideX, insideZ, true));
  assert.ok(query.terrainMeshHeight(insideX, insideZ) - query.rideElevation(insideX, insideZ) > 3);
  const heading = Math.atan2(-frame.side[2], -frame.side[0]);
  const trial = new game.TimeTrial(game.parkCourse, game.stockBike, 'trail', query);
  Object.assign(trial.rider, {
    position: [x, query.rideElevation(x, z) + game.ROAD_Y, z], heading, speed: 8, paved: false,
  });
  for (let tick = 0; tick < 60; tick++) {
    trial.step(drive);
    const [px, py, pz] = trial.rider.position;
    assert.ok(query.terrainMeshHeight(px, pz) - py < .43, 'movement stops outside the rendered mountain');
    assert.equal(trial.freeHazardNotice, null);
  }
  const [dx, , dz] = game.subtract(trial.rider.position, [x, 0, z]);
  assert.ok(dx * Math.cos(heading) + dz * Math.sin(heading) > .15, 'the open road shoulder remains rideable');
}

function assertShundeCameraClearance() {
  const query = game.createWorldQuery('shunde');
  const x = 315.103, z = 81.098, towardBank = 2.327942062451687;
  const rider = { position: [x, query.rideElevation(x, z) + game.ROAD_Y, z], vehicle: 'trail', speed: 2 };
  const focus = game.add(rider.position, [0, alternateCamera.second.lookHeight, 0]);
  const race = { phase: 'free', moved: true, rider };
  assert.ok(query.terrainMeshHeight(x, z) < rider.position[1]);
  for (const [mode, heading] of [['second', towardBank], ['third', towardBank + Math.PI]]) {
    rider.heading = heading + Math.PI;
    const prior = rideCamera(race, 16 / 9, null, 1 / 60, mode, false);
    rider.heading = heading;
    for (const previous of [null, prior]) {
      const camera = rideCamera(race, 16 / 9, previous, 1 / 60, mode, false);
      assert.ok(Math.hypot(...camera.right) > .99, mode + ' view keeps a valid basis');
      for (let step = 1; step <= 100; step++) {
        const [px, py, pz] = game.lerpPoint(focus, camera.eye, step / 100);
        const ground = Math.max(query.rideElevation(px, pz), query.terrainMeshHeight(px, pz) ?? -Infinity);
        assert.ok(py >= ground, mode + ' camera line of sight clears the rendered terrain');
      }
    }
  }
}

// Exercise the actual scene decoration on all four sides of every generic
// base-map parcel, including pieces left by trimming a terrace beside a shop.
function assertBloomsburyFronts() {
  game.setActiveCampus('ucl');
  game.buildRidingScene('ucl');
  const vertices=game.masonry.vertices, walls=[], windowPanes=[];
  for(let i=0;i+43<vertices.length;i+=11) {
    if(vertices[i+1]>3&&vertices[i+9]===0&&vertices[i+10]===0 &&
      vertices[i+20]===1&&vertices[i+21]===0&&vertices[i+31]===1&&vertices[i+32]===1 &&
      Math.hypot(vertices[i+11]-vertices[i],vertices[i+13]-vertices[i+2])<3 &&
      vertices[i+23]-vertices[i+1]>.55 && Math.abs(vertices[i+4])<.01) {
      windowPanes.push({x:(vertices[i]+vertices[i+22])/2,z:(vertices[i+2]+vertices[i+24])/2,nx:vertices[i+3],nz:vertices[i+5]});
    }
    if(vertices[i+10]!==-frontageMaterial.origin || vertices[i+32]>=vertices[i+10]) continue;
    walls.push({x:(vertices[i]+vertices[i+22])/2,z:(vertices[i+2]+vertices[i+24])/2,
      nx:vertices[i+3],nz:vertices[i+5]});
  }
  for(const lot of uclBuildings.filter(lot=>!lot.name)) {
    for(let side=0;side<4;side++) {
      const face=facadeOf(lot,side),[px,,pz]=face.point(0,0,.044),[nx,,nz]=face.normal;
      const onFace=(w,depth)=>Math.abs(w.nx-nx)+Math.abs(w.nz-nz)<.002 &&
        Math.abs((w.x-px)*nx+(w.z-pz)*nz)<depth && Math.abs((w.x-px)*nz-(w.z-pz)*nx)<face.width/2;
      assert.ok(walls.some(w=>onFace(w,.04)) || windowPanes.filter(w=>onFace(w,.75)).length>=4,
        `Missing facade at ${lot.x},${lot.z} side ${side}`);
    }
  }
  const query=game.createWorldQuery('ucl');
  for(const lot of uclBuildings.filter(lot=>lot.streetId)) {
    assert.equal(query.safeToRide(lot.x,lot.z,true),false,'Solid infill on '+lot.streetId);
  }
  for(const [x,z] of [[uclBounds.minX+.39,-119],[uclBounds.maxX-.39,388],
    [30,uclBounds.minZ+londonBoundaryRail.northVerge],[-141,uclBounds.maxZ-.39]]) {
    assert.equal(query.safeToRide(x,z,true),false,'Visible perimeter must stop the rider');
  }
  for(const [x,z] of [[126,286],[155,331],[196,321]]) assert.ok(query.safeToRide(x,z,true),'SOAS walk must stay accessible');
}

const baseline = { ...JSON.parse(readFileSync(fixture, 'utf8')),
  ...JSON.parse(readFileSync(new URL('./fixtures/map-registered-regression.json', import.meta.url), 'utf8')) };
const results = Object.fromEntries((selected.length ? selected : campuses).map(campus => {
  assert.ok(campuses.includes(campus), 'Unknown map: ' + campus);
  assert.ok(baseline[campus], 'Missing map regression baseline: ' + campus);
  return [campus, mapSnapshot(campus)];
}));

for (const [campus, actual] of Object.entries(results)) {
  assert.deepEqual(actual, baseline[campus], campus);
  game.setActiveCampus(campus);
  const file = game.readGhostFile(JSON.stringify(baseline[campus].ghost));
  const { event, opponent } = game.loadFriendGhost(file, campus);
  assert.equal(opponent.time, file.run.time);
  assert.equal(game.ghostCourseKey(event), file.course.layout);
  assert.ok(game.replayAt(opponent, opponent.time / 2, campus).position.every(Number.isFinite));
  console.log(`${campus}: ${actual.routes} fixed routes, ${actual.roads} roads, ${actual.probes} terrain/collision probes, seeded routes where supported and pre-migration ghost match.`);
}
function assertLibraryJunction() {
  game.setActiveCampus('szu');
  game.buildRidingScene('szu');
  const network = game.networkForCampus('szu');
  const exit = network.edges.get('library').find(edge => edge.to === 'eastCentre');
  assert.ok(exit, 'South Library must connect to the east ring road');
  const query = game.createWorldQuery('szu');
  const join = game.along(exit.path, exit.end);
  assert.ok(Math.hypot(join[0]-142, join[2]-30) < .01, 'The two centerlines must meet');
  for (let d = exit.start; d <= exit.end; d += .25) {
    const frame = game.courseFrame(exit.path, d);
    for (const offset of [-1,0,1]) {
      const [x,,z] = game.offsetVertex(frame, offset, 0);
      assert.ok(query.safeToRide(x,z,true) && query.surfaceAt(x,z,true), 'Library junction must be paved and rideable');
    }
  }
  const stops = ['lakeEast','southLibrary','libraryCorner','library','eastCentre','eastHosp','eastTeach','eastSport','eastLixin','northeast'];
  for (const waypoints of [stops, [...stops].reverse()]) {
    const draft = game.buildCustomNetworkRoute('szu', waypoints, network);
    assert.ok(draft.valid, draft.error);
    const junction = waypoints[0] === 'lakeEast' ? exit : network.edges.get('eastCentre').find(edge => edge.to === 'library');
    assert.ok(draft.edges.some(ref => network.edgeById(ref.id,ref.direction) === junction), 'Shared route must use the new junction');
    const { event } = game.resolveRouteRef(draft.code, { networkFor: game.networkForCampus, makeNetworkCourse: game.makeNetworkCourse });
    const trial = new game.TimeTrial(event, game.stockBike, 'bike', query);
    trial.start();
    const run = driveFixedCourse(trial, game);
    assert.equal(trial.phase, 'done');
    assert.equal(trial.nextGate, event.gates.length);
    console.log(`South Library junction: ${event.length.toFixed(1)} m, ${trial.nextGate} gates, ${(run.time / 1000).toFixed(2)} s.`);
  }
}

if (Object.hasOwn(results, 'szu')) {
  assertFlyoverSeams();
  assertSzuOpenGround();
  assertLibraryJunction();
  const endurance = game.coursesByCampus.szu.find(course => course.id === 'endurance');
  // The v3.1.10 layouts also identify previously exported endurance ghosts.
  for (const [direction, layout] of [['forward', '67aafc51'], ['reverse', '7607f390']]) {
    const course = getCourseVariant(endurance, { direction });
    assert.equal(courseLayoutFingerprint(course), layout);
    assert.deepEqual(course.gates.filter(gate => gate.rise > .4).map(gate => gate.half), [3.56]);
    const run = rideCourse(course, false, 450);
    assert.equal(run.phase, 'done', JSON.stringify(run));
    assert.equal(run.passed, course.gates.length);
    console.log('Szu endurance outdoor flyover ' + direction + ': ' + (run.elapsed / 1000).toFixed(3) + ' s.');
  }
  const query=game.createWorldQuery('szu'), event=game.coursesByCampus.szu[0];
  verifyCycleCrossing(baishiBridge,query,event);
  for(const link of game.cityLinks.filter(l=>['立德门','立业门','立言门'].includes(l.name))){
    const points=link.path.rows.filter((r,i,rows)=>i%5===0||i===rows.length-1).map(r=>r.p);
    rideStreetWaypoints(points,query,event,link.name);
    rideStreetWaypoints([...points].reverse(),query,event,link.name);
  }
  const beds=game.citySolid.filter(lot=>lot.w===streetTreeBedStyle.length && lot.depth===streetTreeBedStyle.width);
  assert.ok(beds.length>=4,'The streetscape must contain planted tree beds');
  for(const {path} of [game.openStreets[0],game.openStreets[2]]){
    const segments=game.indexStreets([path]);
    for(const tree of game.treeSites){
      const nearby=segments.get(game.streetCell(tree.x,tree.z))??[];
      const edge=Math.sqrt(Math.min(...nearby.map(seg=>game.streetGapSquared(seg,tree.x,tree.z))))-path.width;
      assert.ok(edge>=0,'Tree trunk in traffic lane');
      if(edge<=2.8+streetTreeBedStyle.width/2){
        assert.ok(beds.some(b=>Math.hypot(b.x-tree.x,b.z-tree.z)<.01),'Paved-verge tree needs a bed');
        assert.ok(edge-streetTreeBedStyle.width/2>=szuStreetRenewal.treeThroughWidth,'Bed narrows through path');
      }
    }
  }
}
if (Object.hasOwn(results, 'ucl')) {
  assertBloomsburyFronts();
  assertStudentPassage();
  assertLondonTraffic();
  const query = game.createWorldQuery('ucl');
  for (const [z, height] of [[254, 0], [258.9, 1.24], [266, 2.48], [280.9, 1.24], [292, 0]]) {
    assert.ok(query.safeToRide(195, z, true), 'IOE west approach is open up to the landing');
    assert.ok(Math.abs(query.rideElevation(195, z) - height) < 1e-8);
    assert.ok(Math.abs(query.terrainMeshHeight(195, z) - height) < 1e-8);
  }
  const square = game.coursesByCampus.ucl.find(course => course.id === 'square-circuit');
  for (const direction of ['forward', 'reverse']) {
    const course = getCourseVariant(square, { direction });
    const run = rideCourse(course, false, 180);
    assert.equal(run.phase, 'done', JSON.stringify(run));
    assert.equal(run.passed, course.gates.length);
  }
}
if (Object.hasOwn(results, 'shunde')) {
  assertShundeParkExploration();
  assertPavilionWaterReturn();
  assertShundeGatePassage();
  assertShundeShortcutTransitions();
  assertShundeCliffApproach();
  assertShundeCliffDrop();
  assertShundeRenderedBank();
  assertShundeCameraClearance();
}
console.log('Targeted map probes passed for the selected maps.');
