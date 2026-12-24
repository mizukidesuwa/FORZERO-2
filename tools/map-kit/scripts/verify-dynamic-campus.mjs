import assert from 'node:assert/strict';
import * as game from '../src/test-exports.js';
import {prepareTraffic} from '../src/render/traffic.js';
import {trafficGroup} from '../src/data/traffic-session.js';
import {driveFixedCourse} from './lib/drive-fixed-course.mjs';
import {commuteDistance} from '../src/world/commute.js';

const seed='dc1-1-77';
const prefs={...game.getPreferences(),traffic:'rush',weather:'day',collision:true,windSpeed:0};
game.setPreferences(prefs);
const routes={gdut:['outer-ring','dorm-express'],zzu:['yuanhe','four-gardens']};
const signature=actors=>actors.map(a=>[a.kind,a.via,a.action?.role,a.start,a.offset,
  ...[-3,0,10.375,80.56,1543].map(t=>game.trafficPosition(a,t)?.point)]);
let previous;
for(const [campus,ids] of Object.entries(routes)) {
  game.setActiveCampus(campus);
  game.buildRidingScene(campus);
  const query=game.createWorldQuery(campus);
  const formation=(key=seed,mode='rush')=>game.makeTrafficFormation(game.trafficSources(),mode,key);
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
        const pose=game.trafficPosition(actor,t-actor.start);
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
    for(let t=0;t<a.timetable.duration;t+=.1) states.add(game.trafficPosition(a,t-a.start)?.behavior);
    const d=a.timetable.duration;
    assert.equal(commuteDistance(a,d+.5-a.start),null);
  }
  for(const state of ['yield','turn','brake','signal','merge','pass','dwell','works','recover']) assert.ok(states.has(state),state);
  for(const t of [-2.99,0,.4999,25.37,88.499,1130.05]) {
    for(const a of actors) {
      const p=game.trafficPosition(a,t);
      if(p) assert.ok(game.trafficCandidates(actors,t,p.point[0],p.point[2],1).includes(a));
    }
  }
  for(const kind of ['car','shared','shuttle']) {
    const a=actors.find(a=>a.kind===kind && game.trafficPosition(a,0)?.opacity===1);
    const {point}=game.trafficPosition(a,0);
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
    for(let t=0;t<=5.49;t+=.05) assert.equal(game.trafficPosition(entry,t)?.entering,true);
  }
  for(const id of ids) {
    const event=game.coursesByCampus[campus].find(e=>e.id===id);
    const trial=new game.TimeTrial(event,game.stockBike,'bike',query);
    const preview=trial.previewEnvironmentKey;
    assert.equal(trial.previewEnvironmentKey,preview);
    trial.start();
    const first=trial.rideEnvironment,old=trial.raceTraffic;
    trial.paused=true;
    assert.equal(game.trialTraffic(trial),old);
    trial.paused=false;
    trial.start();
    assert.notEqual(first.trafficSeed,trial.rideEnvironment.trafficSeed);
    assert.equal(first.windSeed,trial.rideEnvironment.windSeed);
    assert.equal(trafficGroup(trial.environmentKey),preview);
    assert.notDeepEqual(signature(old.vehicles),signature(trial.raceTraffic.vehicles));
    trial.freeRide();
    assert.equal(trial.raceTraffic,null);
    assert.ok(!game.trialTraffic(trial).vehicles.some(v=>old.vehicles.includes(v)));
    const env={...trial.captureStartEnvironment(),trafficSeed:seed};
    assert.notEqual(trial.start(undefined,{mode:'challenge',launch:{vehicle:'bike',parts:{tyres:'stock',gears:'stock',brakes:'stock',frame:'stock',sprint:'stock'},environment:env}}),false);
    assert.equal(trial.rideEnvironment.collision,true);
    const nearby=new Set(),encounters=new Set();
    const step=trial.step.bind(trial);
    let ticks=0;
    trial.step=input=>{
      if(input && ticks++%12===0) {
        const r=trial.rider,t=trial.trafficElapsed,[x,,z]=r.position;
        const fx=Math.cos(r.heading),fz=Math.sin(r.heading);
        let brake=false;
        for(const a of game.trafficCandidates(trial.raceTraffic.vehicles,t,x,z,48)) {
          const pose=game.trafficPosition(a,t);
          if(!pose || pose.opacity<.7) continue;
          const dx=pose.point[0]-x,dz=pose.point[2]-z;
          const ahead=dx*fx+dz*fz,side=dz*fx-dx*fz;
          if(ahead<0 || ahead>48 || Math.abs(side)>9) continue;
          nearby.add(a);
          if(a.action) encounters.add(a);
          if(ahead<16 && Math.abs(side)<a.halfW+1 && r.speed>5) brake=true;
        }
        trial.slowForTraffic=brake;
      }
      step(input && trial.slowForTraffic?{...input,gas:false,brake:true}:input);
    };
    const run=driveFixedCourse(trial,game,{limitSeconds:Math.ceil(event.length/5)+40});
    assert.equal(trial.phase,'done',id);
    assert.equal(trial.nextGate,event.gates.length);
    assert.equal(trial.lastRejoin,-Infinity);
    assert.ok(!trial.rider.collisionRecoveryCount);
    assert.ok(nearby.size && encounters.size,id+' needs encounters');
    console.log(id,{seed,seconds:run.time/1000,gates:trial.nextGate,nearby:nearby.size,
      events:encounters.size,hits:trial.rider.collisionCount??0,rescues:0});
    prefs.traffic='off';
    trial.start();
    assert.deepEqual(game.trialTraffic(trial).vehicles,[]);
    trial.freeRide();
    assert.deepEqual(game.trialTraffic(trial).vehicles,[]);
    prefs.traffic='rush';
  }
}
