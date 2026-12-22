import '../../../FORZERO-6/src/world/bundled-maps.js';
import {setActiveCampus} from '../../../FORZERO-6/src/core/state.js';
import {buildRidingScene} from '../../../FORZERO-6/src/world/scene-builder.js';
import {captureSimulationWorld} from '../../../FORZERO-6/src/world/simulation-world.js';
import {createRideSimulation} from '../../../FORZERO-6/src/simulation/ride.js';
import {createRideEnvironment} from '../../../FORZERO-6/src/world/ride-environment.js';
import {rainPuddleSites} from '../../../FORZERO-6/src/world/environment.js';
import {mkdirSync,readFileSync,writeFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {resolve} from 'node:path';

const root=resolve(import.meta.dirname,'../..');
const params=readFileSync(resolve(root,'baselines/hk-dam-r5/params.json'));
const course=JSON.parse(params).course;
setActiveCampus(course.campus);
buildRidingScene(course.campus);
const world=captureSimulationWorld(course.campus,course.mapRevision);
const q=world.query;
function run({vehicle='bike',rideMode='pro',weather='day',x,z,angle=0,speed=0,ticks=480,drive=()=>[1,0,0,1]}) {
  const event={...course,spawn:[x,course.spawn[1],z],heading:angle};
  const environment=createRideEnvironment({campus:event.campus,id:event.id},{rideMode,traffic:'off',windSpeed:0,collision:true},null,null,{weather});
  const sim=createRideSimulation({world,event,vehicle,parts:{},environment});
  sim.rider.speed=speed;
  const steps=[];
  let serial=0,last=false;
  for(let i=0;i<ticks;i++){
    const [gas,brake,steer,sprint]=drive(i);
    if(brake&&!last)serial++;
    last=brake;
    sim.step({tick:i,gas:!!gas,gasPressure:gas,brake:!!brake,brakePressure:brake,digitalBrake:!!brake,brakePress:serial,left:steer<0,right:steer>0,steering:steer,sprint:!!sprint});
    const r=sim.rider;
    steps.push({gas,brake,steer,sprint,serial,p:r.position,speed:r.speed,heading:r.heading,surface:r.surfaceKind,puddle:!!r.inPuddle,crash:r.crashTime??0,air:r.airtime??0,lean:r.lean,wall:Math.max(0,r.collisionState?.wallUntil??0),energy:r.energy,slip:r.slip??0,pitch:r.terrainContact?.pitch??0,front:r.suspension?.front?.travel??0,rear:r.suspension?.rear?.travel??0,stand:r.stand??0,tuck:r.tuck??0,hazard:r.hazard??''});
  }
  return {vehicle,rideMode,weather,x,z,angle,speed,steps};
}
const p=rainPuddleSites(course.campus)[0];
const cases={
  'grass-bike':{x:-198,z:-204,speed:5},
  'gravel-trail':{x:-174,z:45,speed:4,vehicle:'trail',rideMode:'advanced'},
  'puddle-pro':{x:p.x-3,z:p.z,speed:7,weather:'rain',drive:i=>i<61?[1,0,0,1]:[0,1,-.12,0]},
  'sprint-pro':{x:course.spawn[0],z:course.spawn[2],angle:course.heading,ticks:650,drive:i=>i<520?[1,0,0,1]:[0,1,.1,0]},
  'tuck-bike':{x:-121,z:151,angle:4.2,speed:12,drive:i=>[1,0,i<90?0:.1,1]},
  'air-bike':{x:161,z:78,angle:1.1,speed:12},
  'air-trail':{x:93,z:-181,angle:3.3,vehicle:'trail',speed:18},
  'wall-trail':{x:-150,z:-196,angle:1.3,vehicle:'trail',speed:18,drive:i=>[1,0,i<90?0:1,1]},
  'crash-trail':{x:1,z:155,angle:1.1,vehicle:'trail',speed:18},
  'water-trail':{x:-8,z:-38,angle:2.4,vehicle:'trail',speed:18,drive:i=>[1,0,i<90?0:.7,1]},
};
const result=[];
for(const [name,spec] of Object.entries(cases)){
 const entry=run(spec);
 console.log(name,[...new Set(entry.steps.map(s=>s.surface))].join(','),['air','wall','crash','puddle','hazard','stand','tuck'].filter(k=>entry.steps.some(s=>!!s[k])).join(','));
 result.push({name,...entry});
}
// Keep the original trace stable. Refuse to overwrite it if a dependency changed.
const sha=data=>createHash('sha256').update(data).digest('hex');
const trace=JSON.stringify(result);
const digest=sha(trace);
if(digest!=='a0c2dc808ccd73cc0b333d4962cde4833f56b6f87290bd153f42d95d4ab51178')
  throw new Error('Unexpected v8 trace '+digest+'; inspect the source and input before updating any fixture');
const files=['simulation/ride','simulation/step','ride/physics','ride/dynamics','ride/vehicles',
  'ride/terrain-contact','ride/terrain-transition','ride/rider-contact','world/ride-environment','world/simulation-world'];
const sources=Object.fromEntries(files.map(name=>[name,sha(readFileSync(resolve(root,'../FORZERO-6/src',name+'.js')))]));
mkdirSync(resolve(root,'build'),{recursive:true});
writeFileSync(resolve(root,'build/drive-v8.json'),trace);
writeFileSync(resolve(root,'build/drive-v8-sources.json'),JSON.stringify({
  course,traffic:'off',windSpeed:0,collision:true,parts:{},params:sha(params),sources,trace:digest
},null,2));
