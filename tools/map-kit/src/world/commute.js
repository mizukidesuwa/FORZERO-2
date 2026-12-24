// @ts-check
import { mix } from '../core/math.js';
import { timetable } from './traffic-timetable.js';
import { buildDistrict } from './campus-events.js';
import { Shape } from '../core/shape.js';
import { commuteLines,commuteRules as rules,motorTrafficSpeed,schoolFlow } from '../data/commute.js';
import { courseFrame,joinTrack,offsetVertex } from './geometry.js';
import { emitCampusCommuter } from './assets/traffic-vehicles.js';

/** @typedef {import('../data/commute.js').VehicleKind} Kind */
/** @typedef {import('../data/commute.js').Line} Line */
/** @typedef {{length:number,rows:{p:number[],distance:number}[],width:number}} Path */
/** @typedef {{time:number,distance:number}} Station */
/** @typedef {{model:Shape,lodModel:Shape,pedalModel?:Shape}} Models */
/** @typedef {ReturnType<typeof buildCommute>[number]} Template */
/** @typedef {Template & {direction:number,start:number,offset:number}} ScheduledActor */

/** @param {Kind} kind @param {Shape} distantBike @returns {Models} */
export function commuterModels(kind,distantBike) {
  const {paint}=rules.shapes[kind];
  const mesh=(detail=true,phase=1)=>{
    const shape=new Shape();
    emitCampusCommuter({kind,paint,detail,phase},{shape});
    return shape;
  };
  const bike=rules.shapes[kind].halfW<.5;
  return {model:mesh(),lodModel:bike?distantBike:mesh(false),pedalModel:bike?mesh(true,-1):undefined};
}

/** @param {string} campus @param {{getReplayPaths?:()=>Iterable<Path>,buildNetwork?:()=>any}} provider
 * @param {Line[]} [lines] */
export function buildCommute(campus,provider,lines=commuteLines[campus]) {
  if(!lines) return [];
  const paths=Array.from(provider.getReplayPaths?.()??[]);
  const network=lines.some(line=>typeof line.via==='string')?provider.buildNetwork?.():null;
  /** @type {Map<Kind,Models>} */
  const meshes=new Map();
  const distantBike=new Shape();
  emitCampusCommuter({kind:'bike',paint:rules.shapes.shared.paint,detail:false},{shape:distantBike});
  const district=buildDistrict(campus,network,commuterModels,distantBike);
  return lines.map(({via,kind,counts,stop,lane,oneWay},index)=>{
    const spec=rules.shapes[kind];
    const speed=kind==='car'?motorTrafficSpeed(campus,spec.speed):spec.speed;
    if(!meshes.has(kind)) meshes.set(kind,commuterModels(kind,distantBike));
    /** @type {Path} */
    let path;
    if(typeof via==='number') path=paths[via];
    else {
      const ids=via.split(' ');
      const parts=ids.slice(1).map((to,i)=>{
        const edge=network.edges.get(ids[i])?.find((/** @type {{to:string}} */ e)=>e.to===to);
        if(!edge || network.elevated?.(edge)) throw Error('Missing at-grade commute link '+ids[i]+' → '+to);
        return edge;
      });
      path=joinTrack(parts);
      path.width=Math.min(...parts.map(p=>p.path.width));
    }
    const cycling=spec.halfW<.5;
    const offset=lane??path.width*(cycling?rules.cycleLane:rules.motorLane);
    const leftHand=campus==='ucl';
    return {schoolLine:campus==='whut'?via:undefined,district:index===0?district:null,...spec,.../** @type {Models} */(meshes.get(kind)),kind,path,counts,
      speed,timetable:timetable(path,speed,stop),lane:leftHand?-offset:offset,oneWay,
      terminalFade:rules.fade,reentryDistance:rules.reentry,collisionOpacity:rules.collisionOpacity};
  });
}

/** @param {{timetable:ReturnType<typeof timetable>,start:number,direction:number}} actor @param {number} clock */
export function commuteDistance(actor,clock) {
  const {times,period,duration}=actor.timetable;
  const t=((actor.start+actor.direction*clock)%period+period)%period;
  if(t>duration) return null;
  let a=0,b=times.length-1;
  while(b-a>1) {
    const m=(a+b)>>1;
    if(times[m].time<t) a=m;else b=m;
  }
  const p=times[a],q=times[b];
  return mix(p.distance,q.distance,(t-p.time)/(q.time-p.time));
}

/** @param {Template[]} templates @param {string} mode @param {()=>number} random
 * @param {number[]|null} spawn @param {number} countdown @param {number|null} heading
 * @param {number} [periodId] */
export function scheduleCommute(templates,mode,random,spawn,countdown,heading,periodId=0) {
  /** @type {ScheduledActor[]} */
  const actors=[];
  if(mode==='off') return actors;
  /** @param {ScheduledActor} actor */
  function clearStart(actor) {
    if(!spawn) return true;
    for(let t=-countdown;t<=2;t+=.25) {
      const d=commuteDistance(actor,t);
      if(d===null) continue;
      const [x,,z]=offsetVertex(courseFrame(actor.path,d),actor.offset,0);
      const dx=x-spawn[0],dz=z-spawn[2],range=Math.hypot(dx,dz);
      if(range<rules.spawnRadius+actor.speed*.125 || t===-countdown && heading!==null &&
        range<rules.sight && dx*Math.cos(heading)+dz*Math.sin(heading)>range*rules.sightDot) return false;
    }
    return true;
  }
  for(const line of templates) {
    const flow=periodId&&line.schoolLine?schoolFlow(line.schoolLine,periodId):undefined;
    const count=Math.round(line.counts[mode==='rush'?2:mode==='standard'?1:0]*(flow?.[1]??1));
    const flip=random()<.5?1:-1;
    const forward=line.oneWay?count:flow?Math.round(count*flow[0]):flip===1?Math.ceil(count/2):Math.floor(count/2);
    for(const sign of [1,-1]) {
      const direction=sign*flip,n=direction===1?forward:count-forward;
      if(!n) continue;
      const period=line.timetable.period,spacing=period/n,phase=random()*period;
      let previous=-Infinity;
      for(let i=0;i<n;i++) {
        // Short platoons alternate with open stretches. Shuttles have a
        // minimum time headway longer than the entire stop.
        const paired=i%3===1 && line.halfW<.5 && random()<(mode==='rush'?.86:.38);
        const clock=paired?previous+rules.groupSpacing/line.speed:
          phase+spacing*(i+(random()-.5)*rules.spacingJitter);
        previous=clock;
        const actor={...line,direction,offset:direction*line.lane,start:clock%period};
        if(clearStart(actor)) actors.push(actor);
      }
    }
  }
  return actors;
}
