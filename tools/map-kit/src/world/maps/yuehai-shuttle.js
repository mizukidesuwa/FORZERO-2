// @ts-check
import { ROAD_Y } from '../../core/math.js';
import { liyuan as rules } from '../../data/yuehai-life.js';
import { along, courseFrame, joinTrack, offsetVertex, travelTable } from '../geometry.js';
import { timetable } from '../traffic-timetable.js';
import { commuteDistance } from '../commute.js';
import { elevation } from './yuehai-terrain.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */
/** @typedef {Layout['lines'][number]['path']} Path */
/** @typedef {{path:Path,start:number,end:number}} Section */
/** @typedef {{from:number,to:number,parts:Section[],span:number}} Leg */
/** @typedef {ReturnType<typeof yuehaiShuttle>} Shuttle */

/** @param {Layout} layout @param {number} id @returns {Path} */
export function surveyPath(layout,id) {
  const line=layout.lines.find(row=>row.id===id);
  if(!line) throw Error('Missing Yuehai road '+id);
  return line.path;
}

/** @param {Path} path @param {number} start @param {number} [end] @returns {Section} */
function part(path,start,end=path.length) { return {path,start,end}; }

/** @param {Path} path @param {number} at @param {number} side @param {number} offset */
function pose(path,at,side,offset) {
  const frame=courseFrame(path,at);
  const [x,,z]=offsetVertex(frame,side*offset,0);
  return {p:[x,elevation(x,z)+ROAD_Y,z],heading:Math.atan2(side*frame.f[2],side*frame.f[0])};
}

/** @param {Layout} layout */
export function shuttlePlatforms(layout) {
  return rules.stops.map(stop=>{
    const path=surveyPath(layout,stop.way), [x,,z]=along(path,stop.at);
    return {...stop,x,z,platforms:[1,-1].map(side=>pose(path,stop.at,side,rules.platform))};
  });
}

/** Use the campus ring in either direction and the actual one-way arcs
 * around Xingkong Plaza to serve the two stops on the Ligong spur.
 * @param {Layout} layout */
export function yuehaiShuttle(layout) {
  const stops=shuttlePlatforms(layout);
  const [north,circle,gym,east,west,ridge]=[rules.north,rules.circle,rules.gym,rules.east,rules.west,rules.ridge]
    .map(id=>surveyPath(layout,id));
  const [gate,arena,clinic,sports,sihai,lide,huixing]=stops.map(s=>s.at);
  const hub=stops.length;
  /** @type {Leg[]} */
  const links=[];
  /** @param {number} from @param {number} to @param {Section[]} parts @param {Section[]} [back] */
  function link(from,to,parts,back) {
    /** @param {Section[]} list */
    const span=list=>list.reduce((total,s)=>total+Math.abs(s.end-s.start),0);
    const reverse=back??parts.slice().reverse().map(s=>part(s.path,s.end,s.start));
    links.push({from,to,parts,span:span(parts)},{from:to,to:from,parts:reverse,span:span(reverse)});
  }
  const junctions=[north,gym].map((line,i)=>{
    const [x,,z]=along(line,i?0:line.length);
    const pin=circle.rows.find(/** @param {{p:number[]}} r */ r=>r.p[0]===x&&r.p[2]===z);
    if(!pin) throw Error('Missing Xingkong roundabout junction');
    return pin.distance;
  });
  const [a,b]=junctions;
  link(0,1,[part(north,gate),part(circle,a,b),part(gym,0,arena)],
    [part(gym,arena,0),part(circle,b),part(circle,0,a),part(north,north.length,gate)]);
  link(1,hub,[part(gym,arena)]);
  link(hub,2,[part(east,0,clinic)]);
  link(2,3,[part(east,clinic,sports)]);
  link(3,4,[part(east,sports,sihai)]);
  link(4,5,[part(east,sihai),part(west,0,lide)]);
  link(5,6,[part(west,lide),part(ridge,0,huixing)]);
  link(6,hub,[part(ridge,huixing)]);

  /** @param {string} start @param {string} end */
  function route(start,end) {
    const origin=stops.findIndex(s=>s.id===start),goal=stops.findIndex(s=>s.id===end);
    if(origin<0 || goal<0 || origin===goal) return null;
    const queue=[{node:origin,span:0,legs:/** @type {Leg[]} */([])}];
    const seen=new Set();
    while(queue.length) {
      queue.sort((x,y)=>y.span-x.span);
      const next=queue.pop();
      if(!next||seen.has(next.node)) continue;
      if(next.node===goal) return next;
      seen.add(next.node);
      for(const leg of links) if(leg.from===next.node && !seen.has(leg.to))
        queue.push({node:leg.to,span:next.span+leg.span,legs:next.legs.concat(leg)});
    }
    return null;
  }

  /** @param {string} start @param {string} end */
  function board(start,end) {
    const choice=route(start,end);
    if(!choice) return null;
    const origin=stops.find(s=>s.id===start);
    if(!origin) return null;
    const first=choice.legs[0].parts[0],side=Math.sign(first.end-first.start);
    const waiting=origin.platforms[side===1?0:1];
    /** @type {Section[]} */
    let parts=[];
    let duration=0,length=0;
    const legs=choice.legs.flatMap(edge=>{
      parts.push(...edge.parts);
      if(edge.to===hub) return [];
      // Smooth the lateral offsets as well as the road centre at bends.
      const centre=joinTrack(parts,[]);
      parts=[];
      const path=travelTable(centre.rows.map(/** @param {{p:number[],distance:number}} row */ row=>{
        const before=along(centre,row.distance-4),after=along(centre,row.distance+4);
        const dx=after[0]-before[0],dz=after[2]-before[2],k=rules.lane/Math.hypot(dx,dz);
        return [row.p[0]-k*dz,ROAD_Y,row.p[2]+k*dx];
      }));
      const schedule=timetable(path,rules.cruise);
      const {times}=schedule;
      let elapsed=0,previous=0;
      for(let i=1;i<times.length;i++) {
        const row=times[i],from=times[i-1].distance;
        const slow=Math.min(1,Math.sqrt(Math.min(from+row.distance,2*path.length-from-row.distance)/32));
        elapsed+=Math.max(row.time-previous,(row.distance-from)/(rules.cruise*slow));
        previous=row.time;
        row.time=elapsed;
      }
      schedule.duration=elapsed;
      schedule.period=elapsed+rules.dwell;
      const actor={timetable:schedule,start:0,direction:1};
      const endPart=edge.parts[edge.parts.length-1];
      const stop=stops[edge.to],platform=stop.platforms[endPart.end>endPart.start?0:1];
      const leg={path,actor,stop,platform,begin:duration,arrival:duration+elapsed,offset:length};
      length+=path.length;
      duration+=schedule.period;
      return [leg];
    });
    /** @param {number} seconds */
    function sample(seconds) {
      const elapsed=Math.max(0,seconds);
      const current=legs.find(l=>elapsed<l.arrival+rules.dwell)??legs[legs.length-1];
      const {path,actor,arrival,begin,stop,platform,offset}=current;
      const parked=elapsed>=arrival;
      const d=parked?path.length:commuteDistance(actor,elapsed-begin)??path.length;
      return {...pose(path,d,1,0),remaining:length-offset-d,parked,stop,platform};
    }
    return {waiting,duration,length,legs,sample,wait:rules.wait,
      /** @param {number} seconds */
      approach(seconds) {
        const t=Math.max(0,1-seconds/rules.wait);
        return pose(first.path,first.start-side*rules.cruise*rules.wait*t*t/2,side,rules.lane);
      }};
  }
  return {stops,board,route,
    /** @param {readonly number[]} position */
    nearby([x,,z]) { return stops.find(s=>Math.hypot(s.x-x,s.z-z)<=rules.radius); }};
}
