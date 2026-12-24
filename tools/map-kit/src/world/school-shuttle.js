// @ts-check
import { Shape } from '../core/shape.js';
import { schoolDay as rules } from '../data/whut-day.js';
import { whut } from '../data/whut.js';
import { emitCampusCommuter } from './assets/index.js';
import { commuteDistance } from './commute.js';
import { timetable } from './traffic-timetable.js';
import { courseFrame,joinTrack } from './geometry.js';
import { itinerary } from './maps/campuses/layout.js';

export const shuttleStops=Object.freeze(Object.keys(rules.stops));
/** @param {string} id @param {number} x @param {number} z */
function distance(id,x,z) {
  const [cx,cz]=whut.nodes[id];
  return Math.hypot(cx-x,cz-z);
}
// Keep both the roadside route node and the actual shelter in boarding range.
const platforms=whut.lots.filter(site=>site.form==='station').map(({x,z})=>({
  x,z,id:shuttleStops.reduce((a,b)=>distance(a,x,z)<distance(b,x,z)?a:b),
}));
/** @param {readonly number[]} position @returns {string|undefined} */
export function nearbyStop([x,,z]) {
  return shuttleStops.find(id=>distance(id,x,z)<=rules.stationRadius)??
    platforms.find(p=>Math.hypot(p.x-x,p.z-z)<=rules.stationRadius)?.id;
}
/** @param {string} start @param {string} end @returns {boolean} */
export function validShuttleTrip(start,end) {
  return start!==end&&shuttleStops.includes(start)&&shuttleStops.includes(end);
}

/** Single passenger mesh, independent of the ambient traffic index. */
export function shuttleShape() {
  const shape=new Shape();
  emitCampusCommuter({kind:'shuttle',paint:'#1a978c',detail:true},{shape});
  return shape;
}
/** @typedef {ReturnType<typeof import('./road-network.js').seedRoadNetwork>} RoadGraph */
/** @param {RoadGraph} graph @param {string} start @param {string} end */
export function boardShuttle(graph,start,end) {
  const links=rules.links.map(names=>names.split(' '));
  const line=links.find(ids=>ids.includes(start)&&ids.includes(end));
  if(!line||!validShuttleTrip(start,end)) throw Error('No shuttle between these stops');
  if(line.indexOf(start)>line.indexOf(end)) line.reverse();
  const path=joinTrack(itinerary(graph,line.slice(line.indexOf(start),line.indexOf(end)+1)));
  const schedule=timetable(path,rules.cruise,1,0);
  // Mirror the stopping profile at departure. Use one monotone clock
  // for continuous travel, restoring a ride and skipping to its end.
  const accel=rules.accel;
  for(const row of schedule.times) {
    const coast=rules.cruise**2/(2*accel),d=Math.min(coast,row.distance);
    row.time+=Math.sqrt(2*d/accel)-d/rules.cruise;
  }
  schedule.duration=schedule.times[schedule.times.length-1].time;
  schedule.period=schedule.duration+rules.layover;
  const actor={start:0,direction:1,timetable:schedule};
  const duration=schedule.duration+rules.layover;
  /** @param {number} elapsed */
  function sample(elapsed) {
    const t=Math.max(0,Math.min(elapsed-rules.layover,schedule.duration));
    const d=t>=schedule.duration?path.length:commuteDistance(actor,t)??path.length;
    const {p,f}=courseFrame(path,d);
    return {p,heading:Math.atan2(f[2],f[0]),remaining:path.length-d};
  }
  return {duration,sample,start,end};
}
