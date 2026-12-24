// @ts-check
import { Shape } from '../core/shape.js';
import { clamp, mix, randomSource } from '../core/math.js';
import { encounters, encounterRules as rules } from '../data/campus-events.js';
import { commuteRules } from '../data/commute.js';
import { courseFrame, joinTrack } from './geometry.js';
import { districts } from './maps/campuses/traffic-sites.js';
import { emitCampusSignal } from './assets/index.js';
import { timetable } from './traffic-timetable.js';

/** @typedef {import('../data/commute.js').VehicleKind} Kind */
/** @typedef {import('./road-network.js').NetworkEdge} Edge */
/** @typedef {{edges:Map<string,Edge[]>,elevated:(e:Edge)=>boolean,deckAt:(x:number,z:number)=>number|null}} Graph */
/** @typedef {{model:Shape,lodModel:Shape,pedalModel?:Shape}} Models */
/** @typedef {NonNullable<ReturnType<typeof buildDistrict>>} District */
/** @typedef {ReturnType<typeof corridor>} Corridor */
/** @typedef {{id:string, role:string, at:number, duration:number, advance:number, span:number, lane:number, shift:number, turn?:number, group?:number}} Action */
/** @typedef {{p:number[]}} Gate */

/** @param {Graph} graph @param {string} via */
function corridor(graph,via) {
  const ids=via.split(' ');
  const links=ids.slice(1).map((to,i)=>{
    const edge=graph.edges.get(ids[i])?.find(e=>e.to===to);
    if(!edge || graph.elevated(edge)) throw Error('Invalid event route '+via);
    return edge;
  });
  const path=joinTrack(links);
  path.width=Math.min(...links.map(e=>e.path.width));
  return {via,path,links};
}

/** @param {string} campus @param {Graph} graph
 * @param {(kind:Kind,distant:Shape)=>Models} makeModels @param {Shape} distant
 * @param {import('../data/campus-events.js').EncounterDistrict} [plan] */
export function buildDistrict(campus,graph,makeModels,distant,plan=districts[campus]) {
  if(!plan || !graph) return null;
  const cone=new Shape();
  emitCampusSignal({kind:'cone'},{shape:cone});
  const meshes=[cone];
  /** @type {Map<Kind,Models & {signal:Shape}>} */
  const fleet=new Map();
  for(const kind of /** @type {Kind[]} */(['shared','ebike','shuttle','service'])) {
    const original=makeModels(kind,distant);
    const signal=makeModels(kind,distant).model;
    emitCampusSignal({kind},{shape:signal});
    fleet.set(kind,{...original,signal});
    meshes.push(original.model,original.lodModel,signal);
    if(original.pedalModel) meshes.push(original.pedalModel);
  }
  /** @param {string[]} choices */
  const routes=choices=>choices.map(via=>corridor(graph,via));
  return {campus,cone,meshes,fleet,leftHand:plan.leftHand,sites:plan.sites.map(site=>({...site,...corridor(graph,site.via)})),
    trips:plan.trips.map(routes),gates:plan.gates.map(routes),deckAt:graph.deckAt};
}

/** Stable per road, independent of rendering, vehicle order and frame rate.
 * @param {string} key */
export function stream(key) {
  let hash=2166136261;
  for(const ch of key) hash=Math.imul(hash^ch.charCodeAt(0),16777619);
  return randomSource(hash>>>0);
}

/** @param {Corridor} road @param {number} at @param {Gate[]} gates @param {District} district
 * @param {number[][]} reserved @param {typeof encounters.stop} rule */
function safeSite(road,at,gates,district,reserved,rule) {
  const {path}=road;
  const {maxRider,braking,reaction,gateClear,junctionClear}=rules;
  if(path.width<rules.minHalf || path.width-rules.curbInset<rule.bypass ||
    rules.sight<maxRider*reaction+maxRider**2/(2*braking) ||
    Math.min(at,path.length-at)<junctionClear+rule.span) return false;
  const {p,f}=courseFrame(path,at);
  /** @param {number[]} q */
  const range=q=>Math.hypot(p[0]-q[0],p[2]-q[2]);
  if(gates.some(g=>range(g.p)<gateClear+rule.span) || reserved.some(q=>range(q)<rules.separation)) return false;
  for(let d=at-rules.approach;d<=at+rules.recovery;d+=commuteRules.pitch) {
    const frame=courseFrame(path,d);
    if(district.deckAt(frame.p[0],frame.p[2])!=null || frame.f[0]*f[0]+frame.f[2]*f[2]<.99) return false;
  }
  reserved.push(p);
  return true;
}

/** Plan one bounded period per corridor. All distances are read from monotone
 * timetable segments, so a late snapshot can seek directly into a turn or stop.
 * @param {District} district @param {string} mode @param {string} seed @param {Gate[]} gates
 * @param {number[]|null} spawn @param {number} countdown */
export function planEvents(district,mode,seed,gates,spawn,countdown) {
  const band=Number(seed[4]),tier=mode==='rush'?2:mode==='standard'?1:0;
  const cycle=rules.wavePeriod[tier];
  /** @type {number[][]} */
  const reserved=[];
  /** @param {Corridor} road @param {Kind} kind @param {number} speed @param {number} start
   * @param {Action} action @param {number} [stop] @param {number} [dwell] */
  function driver(road,kind,speed,start,action,stop,dwell) {
    const {path,via}=road;
    const table=timetable(path,speed || rules.pilotSpeed,stop,dwell);
    const assets=district.fleet.get(kind);
    if(!assets) throw Error(kind);
    return {...commuteRules.shapes[kind],...assets,kind,path,via,action,speed,start,timetable:table,
      direction:1,offset:action.lane,terminalFade:commuteRules.fade,collisionOpacity:commuteRules.collisionOpacity,entryGrace:true};
  }
  /** @typedef {ReturnType<typeof driver>} Driver */
  /** @type {Driver[]} */
  const fleet=[];
  /** @param {Driver[]} batch @param {number} period */
  function add(batch,period) {
    for(const actor of batch) actor.timetable.period=period;
    if(spawn) for(const actor of batch) {
      // Conservative launch exclusion, including reverse views.
      for(const row of actor.timetable.times) {
        const dt=((row.time-actor.start+countdown)%period+period)%period;
        if(dt>countdown+rules.minApproach && dt<period-1) continue;
        const {p}=courseFrame(actor.path,row.distance);
        if(Math.hypot(p[0]-spawn[0],p[2]-spawn[2])<commuteRules.sight) return;
      }
    }
    fleet.push(...batch);
  }
  for(const road of district.sites) {
    const random=stream(seed+road.via),{path}=road;
    const choices=road.allow.map(key=>encounters[key]).filter(rule=>rule.bands.includes(band));
    let roll=random()*choices.reduce((sum,rule)=>sum+rule.weight,0);
    const rule=choices.find(rule=>(roll-=rule.weight)<=0);
    if(!rule) continue;
    const fraction=road.fraction+(random()-.5)*rules.stationJitter;
    const at=path.length*fraction;
    if(!safeSite(road,at,gates,district,reserved,rule)) continue;
    const works=rule.contact==='cones';
    const kind=works || (path.width<rules.minHalf+1 && random()<.6)?'service':'shuttle';
    const lane=path.width-rules.curbInset;
    const action={...rule,role:'pilot',at,lane:Math.max(rules.middle,lane-rules.maxShift),shift:Math.min(rules.maxShift,lane-rules.middle)};
    const pilot=driver(road,kind,rules.pilotSpeed,0,action,fraction,rule.duration);
    const table=pilot.timetable.times;
    const stop=table.find((p,i)=>p.distance===table[i+1]?.distance);
    if(!stop) continue;
    const period=Math.max(cycle,pilot.timetable.duration+rule.cooldown);
    const phase=random()*period;
    pilot.start=stop.time-phase;
    action.at=stop.distance;
    const batch=[pilot];
    if(works) {
      for(let i=0;i<4;i++) {
        const d=stop.distance-(i+1)*rules.spacing;
        const cone=driver(road,'service',0,-phase,{...action,role:'cone',at:d,
          lane:lane-(3-i)*rules.taper,shift:0});
        Object.assign(cone,{kind:'cone',model:district.cone,lodModel:district.cone,
          halfW:.27,halfL:.27,height:.9,offset:cone.action.lane,entryGrace:false});
        cone.timetable={times:[{time:0,distance:d},{time:rule.duration,distance:d}],period,duration:rule.duration};
        batch.push(cone);
      }
    } else {
      // A cyclist moves out before the stopped shuttle. A faster neighbour
      // occupies the inside lane briefly, then opens a gap for the return.
      const slow=driver(road,'shared',rules.slowSpeed,at/rules.slowSpeed-phase-rules.mergeTime,
        {...action,role:'pass',lane,shift:Math.max(-rules.maxShift,rules.middle-lane)});
      const fast=driver(road,'ebike',rules.fastSpeed,at/rules.fastSpeed-phase-rules.mergeTime*.5,
        {...action,role:'through',lane:rules.inner,shift:0});
      batch.push(slow,fast);
    }
    add(batch,Math.max(period,...batch.map(a=>a.timetable.duration+rule.cooldown)));
  }
  // Actual connected alternatives, with a stop line before entering the
  // priority road. Narrow links queue in single file.
  const wave=encounters.wave;
  for(const choices of [district.trips[band],...district.gates]) {
    const random=stream(seed+choices[0].via);
    const road=choices[Math.floor(random()*choices.length)];
    const {path,links}=road;
    const turn=links[0].span;
    const speed=road.via.includes('lingE')?rules.turnSpeed:rules.throughSpeed;
    const lane=Math.min(rules.middle,path.width-rules.curbInset);
    const gap=tier===2?rules.rushGap:rules.platoonGap;
    const phase=random()*cycle;
    const count=choices===district.trips[band]?2+tier:1+tier;
    const batch=[];
    for(let i=0;i<count;i++) {
      const actor=driver(road,i%2?'ebike':'shared',speed,phase-i*(gap+rules.waiting),
        {...wave,role:'yield',at:turn-rules.yieldDistance,lane,shift:0,turn},
        (turn-rules.yieldDistance)/path.length,rules.waiting);
      batch.push(actor);
    }
    const duration=batch[0].timetable.duration;
    const period=duration+wave.cooldown;
    const groups=Math.max(1,Math.floor(duration/cycle));
    for(let i=0;i<groups;i++) add(batch.map(a=>({...a,action:{...a.action,group:i},timetable:{...a.timetable},start:a.start+i*period/groups})),period);
  }
  // Plans use unsigned distances from the centre. Mirror the entire
  // manoeuvre, including the cone taper and return, for left-hand traffic.
  if(district.leftHand) for(const actor of fleet) {
    actor.action.lane=-actor.action.lane;
    actor.action.shift=-actor.action.shift;
    actor.offset=actor.action.lane;
  }
  return fleet;
}

/** @param {number} t */
function ease(t) { const u=clamp(t,0,1);return u*u*(3-2*u); }

/** @param {Action} a @param {number} g */
function lateral(a,g) {
  return mix(a.lane,a.lane+a.shift,
    ease((rules.approach-g)/rules.laneShift)*ease((g+rules.recovery)/rules.laneShift));
}

/** @typedef {{offset:number,state:string,signal:boolean,opacity:number,entering:boolean,slope?:number}} EventMotion */
/** @param {{action:Action,path:Corridor['path'],start:number,speed:number,timetable:ReturnType<typeof timetable>}} actor
 * @param {number} time @param {number} distance @param {EventMotion} [out] */
export function eventMotion(actor,time,distance,out) {
  const {action:a}=actor;
  const gap=a.at-distance;
  if(a.role==='cone') {
    const {period,duration}=actor.timetable;
    const age=((time+actor.start)%period+period)%period;
    const opacity=ease(Math.min(age,duration-age)/rules.warningFade), entering=age+1e-9<a.advance;
    if (!out) return {offset:a.lane,state:'works',signal:false,opacity,entering};
    out.offset=a.lane; out.state='works'; out.signal=false; out.opacity=opacity; out.entering=entering;
    out.slope=0;
    return out;
  }
  const pass=a.role==='pass';
  const yieldAt=a.role==='yield';
  const swerving=pass||a.role==='pilot';
  const ahead=actor.speed*a.advance;
  const showing=swerving || yieldAt;
  const state=!showing?'cruise':gap>ahead?'approach':gap>rules.laneShift?'signal':
    gap < -rules.recovery?'cruise':gap < -rules.cornerRadius?'recover':
      pass?'pass':yieldAt?(gap>0?'follow':gap===0?'yield':'turn'):gap>0?'brake':gap<0?'merge':'dwell';
  const signal=showing && gap<ahead && gap>-rules.recovery && Math.sin(time*Math.PI*2*rules.lightHz)>0;
  const offset=lateral(a,gap);
  const slope=swerving?(lateral(a,gap-.5)-lateral(a,gap+.5)):0;
  if (!out) return {offset,state,signal,opacity:1,entering:false,slope};
  out.offset=offset; out.state=state; out.signal=signal; out.opacity=1; out.entering=false; out.slope=slope;
  return out;
}
