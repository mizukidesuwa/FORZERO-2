// Run with Node 22 from FORZERO-2. Only the exporter needs the 6.x tree.
import assert from 'node:assert/strict';
import { mkdir, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import { crc32 } from 'node:zlib';
import '../../../FORZERO-6/src/world/bundled-maps.js';
import { setActiveCampus } from '../../../FORZERO-6/src/core/state.js';
import { buildRidingScene } from '../../../FORZERO-6/src/world/scene-builder.js';
import { getCampusProvider } from '../../../FORZERO-6/src/world/registry.js';
import { trafficSources } from '../../../FORZERO-6/src/world/geometry.js';
import { makeTrafficFormation, trafficPosition, trafficSeedFor } from '../../../FORZERO-6/src/world/traffic.js';
import { shuttleShape } from '../../../FORZERO-6/src/world/school-shuttle.js';
import { makeCourierBeaconShape } from '../../../FORZERO-6/src/race/courier.js';
import { makeVenueMarkerShape } from '../../../FORZERO-6/src/render/venue-markers.js';
import { MAP_VENUE_RULES, VENUE_CATEGORY_META, mapVenuesFor } from '../../../FORZERO-6/src/data/map-venues.js';
import { Shape, readShapeGeometry } from '../../../FORZERO-6/src/core/shape.js';
import { emitTrafficChevron } from '../../../FORZERO-6/src/world/assets/index.js';
import { commuteRules } from '../../../FORZERO-6/src/data/commute.js';
import { trafficImpact, advanceTrafficImpact } from '../../../FORZERO-6/src/ride/traffic-impact.js';

const maps = ['tai-tam-tuk','shunde','shunde2','bloomsbury','yuehai','gdut','whut','zzu'];
const dest = resolve(import.meta.dirname,'../../assets/traffic');
const baseline = resolve(import.meta.dirname,'../../build/traffic-reference');
await mkdir(dest,{recursive:true});
await mkdir(baseline,{recursive:true});

// FZMS v3, the same interleaved 11-float vertices as export-vehicles.mjs.
// Models shared across campuses are serialized only once.
const meshes = [];
const meshKeys = new Map();
const cache = new WeakMap();
function mesh(shape) {
  if (!shape) return -1;
  if (cache.has(shape)) return cache.get(shape);
  const { vertices, indices } = readShapeGeometry(shape);
  assert(vertices.length && indices.length && vertices.length%11===0);
  const vb = Buffer.from(Float32Array.from(vertices).buffer);
  const ib = Buffer.from(Uint32Array.from(indices).buffer);
  const key = crc32(ib,crc32(vb));
  if (!meshKeys.has(key)) {
    meshKeys.set(key,meshes.length);
    meshes.push({vb,ib});
  }
  const index = meshKeys.get(key);
  assert(vb.equals(meshes[index].vb) && ib.equals(meshes[index].ib));
  cache.set(shape,index);
  return index;
}
function pack() {
  const header = Buffer.alloc(140+64*meshes.length);
  header.write('FZMS');
  header.writeUInt32LE(3,4);
  header.writeUInt32LE(meshes.length,8);
  header.write('traffic',56);
  header.write('1',88);
  let offset = header.length;
  meshes.forEach(({vb,ib},i)=>{
    const base = 140+64*i;
    header.write('traffic_'+i,base);
    header.writeUInt32LE(vb.length/44,base+36);
    header.writeUInt32LE(ib.length/4,base+40);
    header.writeBigUInt64LE(BigInt(offset),base+48);
    header.writeBigUInt64LE(BigInt(offset+vb.length),base+56);
    offset += vb.length+ib.length;
  });
  const buf = Buffer.concat([header,...meshes.flatMap(({vb,ib})=>[vb,ib])]);
  buf.writeUInt32LE(crc32(buf.subarray(140),crc32(buf.subarray(0,136))),136);
  return buf;
}
for (const lateral of [true,false]) {
  const shape = new Shape();
  emitTrafficChevron({lateral},{shape});
  mesh(shape);
}

function body(a) {
  return {kind:a.kind??(a.halfL>3.5?'bus':'car'),halfL:a.halfL,halfW:a.halfW,height:a.height,
    model:mesh(a.model),lod:mesh(a.lodModel),pedal:mesh(a.pedalModel),signal:mesh(a.signal)};
}

function data(id,sources) {
  const paths = [], indices = new Map();
  function path(p) {
    if (!indices.has(p)) {
      indices.set(p, paths.length);
      paths.push({length:p.length,width:p.width,rows:p.rows.flatMap(r=>[r.distance,...r.p])});
    }
    return indices.get(p);
  }
  const park = getCampusProvider('shunde')?.parkPath;
  const templates = sources.map(a=>({
    ...body(a),path:path(a.path),speed:a.speed,direction:a.direction,offset:a.offset,loop:a.loop,
    lane:a.lane,oneWay:a.oneWay,counts:a.counts,park:a.path===park,formation:a.formation,
    terminalFade:a.terminalFade,collisionOpacity:a.collisionOpacity,reentryDistance:a.reentryDistance,
    schedule:a.timetable && {period:a.timetable.period,times:a.timetable.times.flatMap(t=>[t.time,t.distance])},
  }));
  const d = sources.find(a=>a.district)?.district;
  let events;
  if (d) {
    const corridor = r=>({via:r.via,path:path(r.path),turn:r.links[0].span,allow:r.allow,fraction:r.fraction});
    for(const site of d.sites) {
      // Free-ride event locations are all on undivided, at-grade links.
      for(const {p} of site.path.rows) assert(d.deckAt(p[0],p[2])==null,site.via);
    }
    events = {leftHand:d.leftHand,sites:d.sites.map(corridor),trips:d.trips.map(a=>a.map(corridor)),
      gates:d.gates.map(a=>a.map(corridor)),cone:mesh(d.cone),
      bodies:Array.from(d.fleet,([kind,models])=>body({kind,...commuteRules.shapes[kind],...models}))};
  }
  return {id,pitch:!!getCampusProvider(id)?.pitchRemoteRiders,paths,templates,events};
}

function sample(a,t) {
  const p = trafficPosition(a,t);
  if (!p) return null;
  return [p.point[0],p.point[2],p.frame.f[0],p.frame.f[2],p.opacity,+!!p.entering,
    p.signal?mesh(a.signal):p.pedal?mesh(a.pedalModel):mesh(a.model)];
}
for (const id of maps) {
  setActiveCampus(id);
  buildRidingScene(id);
  const sources = trafficSources();
  const scene = data(id,sources);
  const tests = [];
  for (const mode of ['sparse','standard','rush']) {
    for (const tide of [0,1,2,3,4,5,6,-1,-2]) {
      const racing = tide<0;
      const variant=tide===-2?{direction:'reverse',laps:3}:undefined;
      const course=tide===-2?'逆向计时':'course';
      const seed = racing?trafficSeedFor({campus:id,id:course,variant}):'dc1-'+tide+'-1234';
      const spawn = sources[0]?.path.rows[0].p??[0,0,0];
      const actors = makeTrafficFormation(sources,mode,seed,racing?spawn:null,3,racing?0:null);
      const times = [-3,0,5.6,13.72,39.96,121.8,654.99];
      tests.push({mode,tide,spawn,times,course,actors:actors.map(a=>times.map(t=>sample(a,t)))});
    }
  }
  await writeFile(join(dest,id+'.json'),JSON.stringify(scene));
  await writeFile(join(baseline,id+'.json'),JSON.stringify(tests));
  console.log(id,sources.length,'sources,',scene.paths.length,'paths,',tests[0].actors.length,'sparse actors');
}
// Passenger transport is separate from the ambient formation. Do not rely on
// the order of campus exports to identify the shuttle or the navigation markers.
const markers = {shuttle:mesh(shuttleShape()),halfLength:commuteRules.shapes.shuttle.halfL,
  beacon:mesh(makeCourierBeaconShape()),range:MAP_VENUE_RULES.visibleRange,venues:{}};
for(const id of maps) markers.venues[id]=mapVenuesFor(id).map(({kind,entry})=>({
  mesh:mesh(makeVenueMarkerShape(VENUE_CATEGORY_META[kind].color)),x:entry[0],z:entry[1]}));
await writeFile(join(dest,'markers.json'),JSON.stringify(markers));
await writeFile(join(dest,'vehicles.fzms'),pack());
const impacts=[];
for(const vehicle of ['bike','trail']) for(const kind of Object.keys(commuteRules.shapes).concat(['bus','cab','cone'])) {
  const rider={vehicle,position:[0,0,0],speed:5,heading:0};
  trafficImpact(rider,{kind},-7,4,-1,0,true);
  const step=[0,0,0];
  advanceTrafficImpact(rider,step,1/120,true);
  impacts.push({vehicle,kind,speed:rider.speed,...rider.trafficKick,step});
}
await writeFile(join(baseline,'impacts.json'),JSON.stringify(impacts));
console.log(meshes.length,'unique traffic meshes');
