import assert from 'node:assert/strict';
import { prepareTraffic } from '../src/render/traffic.js';
import { commuteDistance } from '../src/world/commute.js';
import { setActiveCampus } from '../src/core/state.js';
import { buildRidingScene, coursesByCampus } from '../src/world/scene-builder.js';
import { createWorldQuery } from '../src/world/query.js';
import { makeTrafficFormation, trafficCandidates, trafficPosition } from '../src/world/traffic.js';
import { trafficSources } from '../src/world/geometry.js';

const seed='dc1-1-77';
const routes={gdut:['outer-ring','dorm-express'],zzu:['yuanhe','four-gardens']};
const signature=actors=>actors.map(a=>[a.kind,a.via,a.action?.role,a.start,a.offset,
  ...[-3,0,10.375,80.56,1543].map(t=>trafficPosition(a,t)?.point)]);
let previous;
for(const [campus,ids] of Object.entries(routes)) {
  setActiveCampus(campus);
  buildRidingScene(campus);
  const query=createWorldQuery(campus);
  const formation=(key=seed,mode='rush')=>makeTrafficFormation(trafficSources(),mode,key);
  const actors=formation();
  assert.ok(!previous || actors.every(a=>!previous.has(a.path)));
  previous=new Set(actors.map(a=>a.path));
  assert.deepEqual(formation(seed,'off'),[]);
  assert.deepEqual(signature(actors),signature(formation()));
  assert.notDeepEqual(signature(actors),signature(formation('dc1-1-78')));
  const trips=new Set();
  for(let band=0;band<=6;band++) {
    const plan=formation('dc1-'+band+'-77');
    trips.add(plan.find(a=>a.action?.id==='wave').via);
    for(const actor of plan.filter(a=>a.action)) {
      for(let t=0;t<actor.timetable.duration;t+=.35) {
        const pose=trafficPosition(actor,t-actor.start);
        if(!pose) continue;
        const [x,,z]=pose.point;
        assert.ok(query.safeToRide(x,z,true) && query.surfaceKindAt(x,z)!=='grass',actor.via+' '+[x,z]);
        if(actor.action.role==='cone') {
          assert.equal(pose.entering,Math.round(t*100)/100<actor.action.advance);
          assert.ok(actor.offset-actor.halfW>2.4);
        }
      }
    }
  }
  assert.ok(trips.size>=5);
  const states=new Set();
  for(const a of actors.filter(a=>a.action)) {
    for(let t=0;t<a.timetable.duration;t+=.1) states.add(trafficPosition(a,t-a.start)?.behavior);
    const d=a.timetable.duration;
    assert.equal(commuteDistance(a,d+.5-a.start),null);
  }
  for(const state of ['yield','turn','brake','signal','merge','pass','dwell','works','recover']) assert.ok(states.has(state),state);
  for(const t of [-2.99,0,.4999,25.37,88.499,1130.05]) {
    for(const a of actors) {
      const p=trafficPosition(a,t);
      if(p) assert.ok(trafficCandidates(actors,t,p.point[0],p.point[2],1).includes(a));
    }
  }
  for(const kind of ['car','shared','shuttle']) {
    const a=actors.find(a=>a.kind===kind && trafficPosition(a,0)?.opacity===1);
    const {point}=trafficPosition(a,0);
    const meshes=new Map([a.model,a.lodModel,a.pedalModel].map(m=>[m,m]));
    let seen=0,prior=0;
    for(let d=250;d>=5;d--) {
      const {batches}=prepareTraffic({eye:[point[0]-d,2,point[2]]},0,[a],meshes,()=>0);
      const opacity=[...batches.values()][0]?.[0][1]??0;
      if(!seen && opacity>=.85) seen=d;
      assert.ok(opacity>=prior && opacity-prior<.05);
      prior=opacity;
    }
    assert.ok((seen-10)/(80/3.6+a.speed)>=4);
    console.log(campus,kind,'85% at',seen,'m');
    const entry={...a,direction:1,start:0};
    for(let t=0;t<=5.49;t+=.05) assert.equal(trafficPosition(entry,t)?.entering,true);
  }
  for(const id of ids) {
    const event=coursesByCampus[campus].find(e=>e.id===id);
    assert.ok(event && event.gates.length>=2);
    const active=makeTrafficFormation(trafficSources(),'rush',seed,event.spawn,3,event.heading,event.gates);
    assert.ok(active.length && active.some(actor => actor.action),id+' needs moving traffic');
  }
}
