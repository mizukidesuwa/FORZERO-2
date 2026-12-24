import { dynamicSeed, sessionSeed, tideAt } from '../data/traffic-session.js';
import { climateAt, londonSkySeconds, sunlightAt } from '../data/weather.js';
import { londonTraffic, trafficRules } from '../data/traffic.js';
import { clamp, randomSource } from '../core/math.js';
import { getActiveCampus, getPreferences, worldState } from '../core/state.js';
import { eventMotion,planEvents,stream } from './campus-events.js';
import { planRightOfWay } from './traffic-priority.js';
import { commuteDistance,scheduleCommute } from './commute.js';
import { commuteRules,trafficAtMinute,schoolRush } from '../data/commute.js';
import { trafficSources, courseFrame, offsetVertex } from './geometry.js';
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

export function knownTraffic(mode) {
  return mode === 'off' || mode === 'standard' || mode==='rush' ? mode : 'sparse';
}

export function knownTrafficPreference(value) {
  return value==='auto'?'auto':knownTraffic(value);
}

// Only live input reads wall time. Fixed-step simulation and replay consume
// a frozen mode, including rooms created with the host's local time.
let sampledMinute=-1,localDensity,localTide;
export function liveTide() {
  const minute=Math.floor(Date.now()/60000);
  if(minute!==sampledMinute) {
    const clock=new Date(minute*60000);
    const minutes=clock.getHours()*60+clock.getMinutes();
    localDensity=trafficAtMinute(minutes);
    localTide=tideAt(minutes);
    sampledMinute=minute;
  }
  return localTide;
}

export function liveTraffic(value) {
  if(value!=='auto') return knownTraffic(value);
  liveTide();
  return localDensity;
}

export function trafficSeedFor(event, round) {
  if (round?.trafficMinute != null) return sessionSeed(tideAt(round.trafficMinute),round.trafficSeed);
  if (round) return round.trafficSeed ?? (event.id + ':' + round.goAt);
  if (event?.seed) return event.seed;
  const variant = event?.variant
    ? `${event.variant.direction ?? 'forward'}:${event.variant.laps ?? 1}`
    : 'forward:1';
  const environment = event?.environment;
  const weather = environment?.weather ?? 'day';
  const wind = environment
    ? `${Number(environment.speed ?? 0).toFixed(1)}@${Number(environment.angle ?? 0).toFixed(3)}`
    : 'none';
  return [trafficRules.seedPrefix, trafficRules.seedVersion, event?.campus ?? 'unknown', event?.id ?? 'course', variant, weather, wind].join(':');
}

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

let londonTime, lastMinute=-1, localMinute=720;
// Precipitation keeps running while sunlight is held still. Legacy London
// rides retain the original combined clock until the rider customizes it.
export function trialSkyTime(trial,clock=raceTrafficTime(trial)){
  if(worldState.onlineRoom && !trial.rideEnvironment)return 0;
  if(trial.rideEnvironment || trial.phase!=='free')return Math.max(0,clock);
  if(trial.event?.campus!=='bloomsbury'||getPreferences()?.sky)return clock;
  return londonClock(clock,getPreferences()?.londonDay);
}

function londonClock(clock,mode){
  if(mode==='real'){
    const minute=Math.floor(Date.now()/60000);
    if(lastMinute!==minute){
      londonTime??=new Intl.DateTimeFormat('en-GB',{timeZone:'Europe/London',hourCycle:'h23',hour:'2-digit',minute:'2-digit'});
      const [h,m]=londonTime.format(minute*60000).split(':').map(Number);
      localMinute=h*60+m;
      lastMinute=minute;
    }
  }
  return londonSkySeconds(clock,mode,localMinute);
}

/** Independent lighting phase, or null for an unmodified preset. */
export function trialSunTime(trial) {
  const room=worldState.onlineRoom;
  const settings=trial.rideEnvironment ?? room?.state ?? getPreferences();
  if(!settings?.sky)return null;
  const free=!room && !trial.rideEnvironment && trial.phase==='free';
  if(free && trial.event?.campus==='bloomsbury' && settings.londonDay==='real')return londonClock(0,'real');
  const elapsed=free ? trial.freeClock-trial.sunOrigin : trial.rideEnvironment ? raceTrafficTime(trial) : 0;
  return sunlightAt(elapsed,settings.sky);
}

export function trialTraffic(trial) {
  if ((trial.rideEnvironment || trial.phase !== 'free') && trial.raceTraffic) return trial.raceTraffic;
  const session = worldState.onlineRoom;
  const prefs = getPreferences();
  const minute=!session && trial.phase==='free' ? trial.storyMinute ??
    (prefs?.traffic==='auto' && (prefs.sky || prefs.weather==='cycle') ? climateAt(trialSunTime(trial) ?? trialSkyTime(trial)).minute : undefined) : undefined;
  const mode = minute!=null&&prefs?.traffic!=='off'?trafficAtMinute(minute):liveTraffic(session ? session.state.traffic : prefs?.traffic);
  const activeCampus = getActiveCampus();
  const revision = worldState.trafficSceneRevision;
  const cache = trial.freeTraffic;
  const sameScene=cache?.campus===activeCampus && cache.revision===revision;
  const auto=!session && prefs?.traffic==='auto';
  const time=trial.freeClock??0;
  const tide=session?0:minute!=null?tideAt(minute):liveTide();
  const schoolPeriod=minute!=null&&activeCampus==='whut'?schoolRush(minute):0;
  if(sameScene && cache.mode===mode && cache.tide===tide && (cache.schoolPeriod??0)===schoolPeriod) {
    if(!cache.incoming || Math.abs(time-cache.checked)<commuteRules.transitionSeconds) return cache;
  } else {
    const nonce=sameScene?cache.nonce:session?.state.round?.trafficSeed ?? crypto.getRandomValues(new Uint32Array(1))[0];
    const seed=sessionSeed(tide,nonce);
    const incoming=makeTrafficFormation(trafficSources(),mode,seed,null,3,null,[],schoolPeriod);
    // Fade in nearby traffic at the free-ride clock. Later entries
    // from the ends of open routes already have a timed approach.
    if(!sameScene && trial.rider?.position && !session) {
      const [x,,z]=trial.rider.position;
      for(let i=incoming.length-1;i>=0;i--) {
        const p=trafficPosition(incoming[i],time)?.point;
        if(p && Math.hypot(p[0]-x,p[2]-z)<commuteRules.spawnRadius) incoming[i].revealAt=time;
      }
    }
    if(!sameScene || mode==='off') {
      return trial.freeTraffic={mode,campus:activeCampus,revision,auto,seed,nonce,tide,schoolPeriod,vehicles:incoming};
    }
    Object.assign(cache,{incoming,outgoing:cache.vehicles,admitted:[],mode,auto,seed,tide,schoolPeriod});
  }
  // Keep close traffic on its current trajectory, and introduce the next
  // timetable at a distance so a period change cannot spawn a car on the rider.
  const [x,,z]=trial.rider.position;
  const near=actor=>{
    const p=cachedTrafficPosition(actor,time)?.point;
    return p && Math.hypot(p[0]-x,p[2]-z)<commuteRules.transitionRange;
  };
  cache.checked=time;
  cache.outgoing=cache.outgoing.filter(near);
  const waiting=[];
  for(const actor of cache.incoming) (near(actor)?waiting:cache.admitted).push(actor);
  cache.vehicles=cache.outgoing.concat(cache.admitted);
  cache.incoming=cache.outgoing.length || waiting.length?waiting:null;
  return cache;
}

export function stageRaceTraffic(trial, environment = null) {
  const session = worldState.onlineRoom;
  const prefs = getPreferences();
  const mode = environment?.trafficMode ?? liveTraffic(session ? session.state.traffic : prefs?.traffic);
  const seed = environment?.trafficSeed ?? trafficSeedFor(trial.event, session?.state.round);
  trial.trafficElapsed = 0;
  trial.raceTraffic = {
    mode, seed,
    vehicles: makeTrafficFormation(trafficSources(), mode, seed, trial.rider.position, trial.countdown, trial.rider.heading,trial.event.gates),
  };
}

export function raceTrafficTime(trial) {
  if (trial.phase === 'count') return -trial.countdown;
  return trial.phase === 'free' ? trial.freeClock : trial.trafficElapsed ?? 0;
}
