// @ts-check
// Run after tools/official-courses/export.mjs. Runtime consumes only the local map snapshot.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFile, writeFile, mkdir } from 'node:fs/promises';
import { resolve } from 'node:path';
import '../../../FORZERO-6/src/world/bundled-maps.js';
import { mapDefinitions } from '../../../FORZERO-6/src/data/maps.js';
import { rivalRules } from '../../../FORZERO-6/src/data/race.js';
import { onlineContactRules } from '../../../FORZERO-6/src/data/traffic.js';
import { vehicleBenchmark } from '../../../FORZERO-6/src/race/records.js';
import { prepareRivals, stepRivals } from '../../../FORZERO-6/src/race/rivals.js';
import { courseFrame } from '../../../FORZERO-6/src/world/geometry.js';
import { makeLayout } from '../../../FORZERO-6/src/world/maps/bloomsbury-layout.js';
import { createWorldQuery } from '../../../FORZERO-6/src/world/query.js';
import { resolveRouteRef } from '../../../FORZERO-6/src/world/route-resolver.js';
import { coursesByCampus } from '../../../FORZERO-6/src/world/scene-builder.js';
import { makeNetworkCourse, networkForCampus } from '../../../FORZERO-6/src/world/seed-courses.js';

const check = process.argv.includes('--check');
const root = resolve(import.meta.dirname, '../../assets/maps');
const reference = resolve(import.meta.dirname, '../../build/rivals');
const baseline = JSON.parse(await readFile(resolve(import.meta.dirname,'reference.json'),'utf8'));
/** @param {string|Buffer} data */
const digest = data => createHash('sha256').update(data).digest('hex');
for (const [file,expected] of Object.entries(baseline.sourceSha256)) {
  const text=await readFile(resolve(import.meta.dirname,'../../../FORZERO-6/src',file),'utf8');
  const hash=digest(text.replaceAll('\r\n','\n'));
  if (hash!==expected) console.warn('Source differs from',baseline.commit,file,hash);
}
await mkdir(reference, {recursive:true});
const london = makeLayout();
const vehicles = /** @type {const} */ (['bike','trail']);

/** @param {any} event @param {any} world @param {'bike'|'trail'} vehicle */
function benchmark(event, world, vehicle) {
  const {run, medals} = vehicleBenchmark(event, vehicle);
  const count = event.campus==='bloomsbury' ? Math.ceil(event.length*2)+1 : 0;
  const data = Buffer.alloc(24+8*run.splits.length+27*run.samples.length+6*count);
  let p = data.writeDoubleLE(medals.gold);
  p = data.writeDoubleLE(run.time,p);
  for (const t of run.splits) p=data.writeDoubleLE(t,p);
  p=data.writeUInt32LE(run.samples.length,p);
  // packPose has already quantized distance and time to .001 and heading to .0001.
  for (const [t,x,y,z,h,v,d,s] of run.samples) {
    p=data.writeUInt32LE(Math.round(t*1000),p);
    p=data.writeInt32LE(Math.round(x*1000),p);
    p=data.writeInt32LE(Math.round(y*1000),p);
    p=data.writeInt32LE(Math.round(z*1000),p);
    p=data.writeInt16LE(Math.round(h*10000),p);
    p=data.writeInt16LE(Math.round(v*1000),p);
    p=data.writeUInt32LE(Math.round(d*1000),p);
    p=data.writeInt16LE(Math.round(s*1000),p);
    p=data.writeUInt8(Number(world.riderGrade([x,y,z],h)>rivalRules.minimumGrade),p);
  }
  p=data.writeUInt32LE(count,p);
  // Same half-metre stencil as prepareLondonLine, using the original paved and obstruction probes.
  const edge=onlineContactRules.bodies[vehicle].halfWidth+.16;
  for(let i=0;i<count;i++) {
    const d=i*.5,{p:point,side}=courseFrame(event.path,d);
    const a=courseFrame(event.path,d-2).f,b=courseFrame(event.path,d+2).f;
    p=data.writeFloatLE(Math.min(1,Math.hypot(a[0]-b[0],a[2]-b[2])),p);
    for(const sign of [-1,1]) {
      let room=0;
      for(let k=1;k<=12;k++) {
        const x=point[0]+side[0]*sign*k*.25,z=point[2]+side[2]*sign*k*.25;
        if(!london.paved(x,z,-edge)||world.treeBlocks(x,z,edge)||world.buildingAt(x,z,edge)) break;
        room=k;
      }
      p=data.writeUInt8(room,p);
    }
  }
  assert.equal(p,data.length);
  return data;
}

/** @param {any} event @param {any} world @param {string} code */
function snapshot(event, world, code) {
  const rows=event.path.rows;
  const header=Buffer.alloc(17+event.gates.length*8+rows.length*24);
  let p=header.writeDoubleLE(event.path.width??rivalRules.defaultRoadHalf);
  p=header.writeUInt8(Number(Boolean(event.flyover)),p);
  p=header.writeUInt32LE(event.gates.length,p);
  for(const g of event.gates) p=header.writeDoubleLE(g.distance,p);
  p=header.writeUInt32LE(rows.length,p);
  for(const row of rows) {
    p=header.writeDoubleLE(row.p[0],p);
    p=header.writeDoubleLE(row.p[2],p);
    p=header.writeDoubleLE(row.distance,p);
  }
  const blocks=vehicles.map(v=>benchmark(event,world,v));
  const body=Buffer.concat([Buffer.from(code+'\0'),header,...blocks]);
  const size=Buffer.alloc(4);
  size.writeUInt32LE(body.length);
  return Buffer.concat([size,body]);
}

/** @param {any} event @param {any} world @param {string} code */
async function record(event,world,code) {
  for (const vehicle of vehicles) {
    const rider={vehicle,position:event.spawn,heading:event.heading,speed:0};
    /** @type {any} */
    const trial={event,worldQuery:world,rider,aiCount:3,aiDifficulty:'strong',raceMode:'team',
      rideEnvironment:{collision:true,weather:'day'},trafficElapsed:0,elapsed:0,nextGate:0};
    trial.rivals=prepareRivals(trial);
    const rows=[];
    for(let i=0;i<24000;i++) {
      if(i) trial.trafficElapsed+=1/120;
      stepRivals(trial,i?1/120:0);
      for(const {pose,finished} of trial.rivals) {
        rows.push(...pose.position,pose.heading,pose.speed,pose.progress,finished??0);
      }
      if(i) trial.elapsed+=1000*(1/120);
      if(trial.rivals.every(/** @param {any} a */a=>a.finished!==null)) break;
    }
    const name=event.campus+'-'+vehicle;
    const data=Buffer.from(new Float64Array(rows).buffer);
    assert.deepEqual({steps:rows.length/21,sha256:digest(data)},baseline.references[name],name+' source reference changed');
    const path=resolve(reference,name+'.bin');
    if (check) assert.ok(data.equals(await readFile(path)),path+' differs');
    else await writeFile(path,data);
    console.log('Reference',code,vehicle,rows.length/21,'steps');
  }
}

for(const {id:campus,mapRevision} of mapDefinitions()) {
  const world=createWorldQuery(campus,mapRevision);
  const blocks=[Buffer.from('FZRV1'+mapRevision+'\0')];
  for(const kind of ['official','designed']) {
    const manifest=await readFile(resolve(root,campus,kind+'.json'),'utf8').catch(error=>{
      if(kind==='designed' && error.code==='ENOENT') return null;
      throw error;
    });
    if(!manifest) continue;
    const catalog=JSON.parse(manifest);
    assert.equal(catalog.mapRevision,mapRevision);
    for(const base of catalog.courses) for(const variant of base.variants) {
      const ref=resolveRouteRef(variant.code,{coursesByCampus,networkFor:networkForCampus,makeNetworkCourse});
      assert.ok(ref && ref.event.length===variant.length);
      if(variant.code==='R1.tai-tam-tuk.f.tai-tam-endurance.forward.1' ||
        variant.code==='R1.bloomsbury.f.quad.forward.1') await record(ref.event,world,variant.code);
      blocks.push(snapshot(ref.event,world,variant.code));
    }
  }
  const asset=Buffer.concat(blocks),path=resolve(root,campus,'rivals.fzrv');
  if(check) assert.ok(asset.equals(await readFile(path)),path+' differs');
  else await writeFile(path,asset);
  console.log(campus,blocks.length-1,'variants',asset.length,'bytes');
}
