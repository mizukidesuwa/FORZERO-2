import { dynamicSeed } from '../data/traffic-session.js';
import { londonTraffic } from '../data/traffic.js';
import { clamp, randomSource } from '../core/math.js';
import { eventMotion,planEvents,stream } from './campus-events.js';
import { planRightOfWay } from './traffic-priority.js';
import { commuteDistance,scheduleCommute } from './commute.js';
import { commuteRules } from '../data/commute.js';
import { courseFrame, offsetVertex } from './geometry.js';
import { getCampusProvider } from './registry.js';

export function trafficPosition(actor, time) {
  return locateTraffic(actor,time);
}

/** One synchronous prediction chain per consumer. A result is valid only
 * until the next sample. Never put these probes into the physics cache.
 * @returns {typeof trafficPosition} */
export function createTrafficProbe() {
  const out=trafficOutput();
  const motion={offset:0,state:'',signal:false,opacity:1,entering:false,slope:0};
  return (actor,time)=>locateTraffic(actor,time,out,motion);
}

function trafficOutput() {
  return {frame:{p:[0,0,0],f:[0,0,0],side:[0,0,0]},point:[0,0,0],
    opacity:0,entering:false,signal:undefined,behavior:undefined,pedal:false};
}

function locateTraffic(actor,time,out,action) {
  const { path, start, speed, direction, offset, reentryDistance = 0, terminalFade } = actor;
  const cycle = path.length + reentryDistance;
  const distance=actor.timetable?commuteDistance(actor,time):wrapDistance(start+direction*speed*time,cycle);
  if(distance===null || distance>=path.length) return null;
  const frame = courseFrame(path, distance, actor.loop, out?.frame);
  const entryAge=time-(actor.revealAt??-Infinity);
  const motion=actor.action?eventMotion(actor,time,distance,action):null;
  const point=offsetVertex(frame,motion?.offset??offset,.042,out?.point);
  if(motion?.slope) {
    const angle=Math.atan2(frame.f[2],frame.f[0])+Math.atan(motion.slope);
    frame.f[0]=Math.cos(angle); frame.f[1]=0; frame.f[2]=Math.sin(angle);
    frame.side[0]=-frame.f[2]; frame.side[2]=frame.f[0];
  }
  // Use world time/distance only. Even at full speed the entry is readable
  // for four seconds before it can impart an impulse.
  const sinceEntry = actor.entryGrace && terminalFade
    ? (direction > 0 ? distance : path.length-distance) / speed : Infinity;
  const opacity = sinceEntry < Infinity
    ? clamp(Math.min(sinceEntry / commuteRules.entryFade,
        (direction > 0 ? path.length-distance : distance) / terminalFade), 0, 1)
    : terminalFade ? clamp(Math.min(distance, path.length - distance) / terminalFade, 0, 1) : 1;
  const pose=out??{frame,point,opacity:0,entering:false,signal:undefined,behavior:undefined,pedal:false};
  pose.opacity=Math.min(motion?.opacity??1,opacity,clamp(entryAge/commuteRules.entryFade,0,1));
  pose.entering=motion?.entering || Math.min(sinceEntry,entryAge) < commuteRules.entryGrace;
  pose.signal=motion?.signal;
  pose.behavior=motion?.state;
  pose.pedal=actor.pedalModel && Math.floor(distance/commuteRules.pedalMeters)%2===1;
  return pose;
}

// One reusable pose per actor. The fixed clock allows rendering and collision
// to share that result until the same actor is sampled at another instant.
const trafficPoseCache = new WeakMap();

/** Borrow until this actor is sampled again. Retained snapshots and
 * predictions use trafficPosition and createTrafficProbe respectively. */
export function cachedTrafficPosition(actor, time) {
  const { path, start, speed, direction, offset, reentryDistance = 0, terminalFade, loop } = actor;
  let cached = trafficPoseCache.get(actor);
  if (!cached) {
    cached={time,path,start,speed,direction,offset,reentryDistance,terminalFade,loop,
      output:trafficOutput(),motion:{offset:0,state:'',signal:false,opacity:1,entering:false,slope:0},pose:null};
    trafficPoseCache.set(actor,cached);
  } else {
    if (cached.time===time && cached.path===path && cached.start===start && cached.speed===speed &&
        cached.direction===direction && cached.offset===offset && cached.reentryDistance===reentryDistance &&
        cached.terminalFade===terminalFade && cached.loop===loop) return cached.pose;
    cached.time=time; cached.path=path; cached.start=start;
    cached.speed=speed; cached.direction=direction; cached.offset=offset;
    cached.reentryDistance=reentryDistance; cached.terminalFade=terminalFade; cached.loop=loop;
  }
  cached.pose=locateTraffic(actor,time,cached.output,cached.motion);
  return cached.pose;
}

// Index each formation on a fixed half-second boundary. Expand each
// indexed point by the maximum displacement until the next boundary,
// including the invisible part of an open route's return. Always check
// exact pose, height and collision at the original physics clock.
const buckets=new WeakMap();
export function trafficCandidates(actors,time,x,z,radius) {
  if(!actors?.length || actors.length<commuteRules.near || !Number.isFinite(time)) return actors;
  const {cellSize,bucketSeconds,guard}=commuteRules;
  const tick=Math.floor(time/bucketSeconds);
  let state=buckets.get(actors);
  if(state?.tick!==tick || state.size!==actors.length) {
    const grid=new Map();
    for(let i=0;i<actors.length;i++) {
      const actor=actors[i],t=tick*bucketSeconds;
      // Some legacy routes wrap directly from the last point to the
      // first. Index both sides of that discontinuity for this time bucket.
      const pose=cachedTrafficPosition(actor,t);
      const wraps=!actor.timetable && !actor.reentryDistance &&
        Math.floor((actor.start+t*actor.direction*actor.speed)/actor.path.length)!==
        Math.floor((actor.start+(t+bucketSeconds)*actor.direction*actor.speed)/actor.path.length);
      let first;
      const add=entry=>{
        if(!entry) return;
        const key=Math.floor(entry.point[0]/cellSize)*4096+Math.floor(entry.point[2]/cellSize);
        if(key===first) return;
        first=key;
        if(!grid.has(key)) grid.set(key,[]);
        grid.get(key).push(i);
      };
      add(pose);
      if(!pose || wraps) add(cachedTrafficPosition(actor,t+bucketSeconds));
    }
    state={tick,size:actors.length,grid,lookups:new Map()};buckets.set(actors,state);
  }
  const lo=Math.floor((x-radius-guard)/cellSize),hi=Math.floor((x+radius+guard)/cellSize);
  const top=Math.floor((z-radius-guard)/cellSize),bottom=Math.floor((z+radius+guard)/cellSize);
  const key=lo+','+hi+','+top+','+bottom;
  let list=state.lookups.get(key);
  if(!list) {
    const found=[];
    for(let i=lo;i<=hi;i++) for(let j=top;j<=bottom;j++) {
      const group=state.grid.get(i*4096+j);
      if(group) found.push(...group);
    }
    list=[...new Set(found)].sort((a,b)=>a-b).map(i=>actors[i]);
    state.lookups.set(key,list);
  }
  return list;
}

const wrapDistance = (distance, cycle) => ((distance % cycle) + cycle) % cycle;

/** @param {number[] | null} [spawn] @param {number | null} [heading] */
export function makeTrafficFormation(actors, mode, seed, spawn = null, countdown = 3, heading = null, gates = [], schoolPeriod = 0) {
  if (mode === 'off') return [];
  let hash = 2166136261;
  for (const ch of String(seed)) hash = Math.imul(hash ^ ch.charCodeAt(0), 16777619);
  const random = randomSource(hash >>> 0);
  const parkPath = getCampusProvider('shunde')?.parkPath ?? null;
  const groups = new Map(), lineup = [],scheduled=[];
  for (const actor of actors) {
    if(actor.timetable) { scheduled.push(actor); continue; }
    if (!groups.has(actor.path)) groups.set(actor.path, []);
    groups.get(actor.path).push(actor);
  }
  for (const [path, pool] of groups) {
    const park = Boolean(parkPath && path === parkPath);
    const { formation, reentryDistance = 0 } = pool[0];
    const cycle = path.length + reentryDistance;
    const cap = mode==='rush'?pool.length:formation?.[mode] ?? (park ? (mode === 'standard' ? 5 : 3) : (mode === 'standard' ? 7 : 4));
    const count = Math.min(cap, pool.length);
    const speedByDirection = {
      1: pool[0].speed * (.86 + random() * .25),
      '-1': pool[0].speed * (.86 + random() * .25),
    };
    const placed = [];
    let busCount = 0;
    const firstDirection = random() < .5 ? -1 : 1;
    for (let i = 0; i < count; i++) {
      const pair = !formation && i % 3 === 1 && (mode === 'standard' || random() < .38);
      const leader = pair ? placed.at(-1) : null;
      const direction = leader?.direction ?? (i % 2 ? -firstDirection : firstDirection);
      const available = pool.filter(actor =>
        actor.direction === direction && (actor.kind !== 'bus' || busCount < londonTraffic.busesPerRoute));
      if (!available.length) continue;
      const pick = available[Math.floor(random() * available.length)];
      const speed = speedByDirection[direction];
      for (let tries = 0; tries < 30; tries++) {
        const ahead = leader && tries === 0 ? leader.start + direction * (park ? 29 : 22) : random() * cycle;
        const start = wrapDistance(ahead, cycle);
        const actor = { ...pick, direction, start, speed };
        if (placed.some(other => {
          if (direction !== other.direction) return false;
          const gap = Math.abs(start - other.start);
          return Math.min(gap, cycle - gap) < (formation?.gap ?? (park ? 27 : 20));
        })) continue;
        if (spawn) {
          let blocked = false;
          for (let t = -countdown; t <= 2; t += .25) {
            const pose = trafficPosition(actor, t);
            if (!pose) continue;
            const dx = pose.point[0] - spawn[0], dz = pose.point[2] - spawn[2];
            const range = Math.hypot(dx, dz);
            if (range < 28 + speed * .125 || (t === -countdown && formation && heading !== null &&
                range < formation.sightDistance && dx * Math.cos(heading) + dz * Math.sin(heading) > range * formation.sightDot)) {
              blocked = true;
              break;
            }
          }
          if (blocked) continue;
        }
        placed.push(actor);
        if (actor.kind === 'bus') busCount++;
        break;
      }
    }
    lineup.push(...placed);
  }
  const commuters=dynamicSeed(seed)?scheduled.flatMap((line,index)=>
    scheduleCommute([line],mode,stream(seed+':line:'+index),spawn,countdown,heading,schoolPeriod)):
    scheduleCommute(scheduled,mode,random,spawn,countdown,heading);
  const vehicles=lineup.concat(commuters);
  if(dynamicSeed(seed)) {
    for(const actor of vehicles) {
      actor.entryGrace=true;
      if(!actor.loop && !actor.terminalFade) {
        const {rows}=actor.path,first=rows[0].p,last=rows.at(-1).p;
        if(Math.hypot(first[0]-last[0],first[2]-last[2])>commuteRules.pitch) {
          actor.terminalFade=commuteRules.fade;
          actor.collisionOpacity=commuteRules.collisionOpacity;
        }
      }
    }
    const district=scheduled.find(actor=>actor.district)?.district;
    if(district) {
      const events=planEvents(district,mode,seed,gates,spawn,countdown);
      planRightOfWay(vehicles,events);
      vehicles.push(...events);
    }
  }
  return vehicles;
}
