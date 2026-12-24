// @ts-check
import { encounterRules as rules } from '../data/campus-events.js';
import { commuteDistance } from './commute.js';
import { courseFrame,offsetVertex } from './geometry.js';

/** @typedef {ReturnType<typeof import('./campus-events.js').planEvents>[number]} Driver */
/** @typedef {Pick<Driver,'path'|'direction'|'speed'|'offset'|'start'|'halfW'|'halfL'> & {timetable?:Driver['timetable'],reentryDistance?:number}} Major */
/** Locate the conflict zone once per crossing, never query by camera or rider.
 * @param {Major} actor @param {number[]} junction @param {number} time */
function occupies(actor,junction,time) {
  const period=actor.path.length+(actor.reentryDistance??0);
  const d=actor.timetable ? commuteDistance({...actor,timetable:actor.timetable},time) :
    ((actor.start+actor.speed*actor.direction*time)%period+period)%period;
  if(d===null || d>actor.path.length) return false;
  const p=offsetVertex(courseFrame(actor.path,d),actor.offset,0);
  return Math.hypot(p[0]-junction[0],p[2]-junction[2])<actor.halfL+rules.queueGap;
}

/** Insert additional dwell at a stop line. A group shares the leader's
 * delay so the following riders leave the same braking and turn clearance.
 * The reserve is taken from the hidden return leg, not from driving speed.
 * @param {Major[]} priority @param {Driver[]} drivers */
export function planRightOfWay(priority,drivers) {
  const waits=new Map();
  for(const driver of drivers) {
    const {action,via,timetable}=driver;
    if(action.role!=='yield' || action.turn===undefined) continue;
    const {times,period}=timetable;
    const index=times.findIndex((row,i)=>i>0 && row.distance===times[i-1].distance);
    if(index<1) continue;
    action.at=times[index].distance;
    const junction=courseFrame(driver.path,action.turn).p;
    const crossing=times.find(row=>row.distance>=Number(action.turn));
    if(!crossing) continue;
    const arrival=((crossing.time-driver.start)%period+period)%period;
    // Only an approaching group can wait at this junction this lap.
    // Vehicles already downstream at the start stay on their original path.
    const id=via+':'+action.group;
    let wait=waits.get(id);
    if(wait===undefined) {
      wait=0;
      for(let slot=0;slot<rules.prioritySteps;slot++) {
        const t=arrival+wait;
        const blocked=priority.some(a=>occupies(a,junction,t)||
          occupies(a,junction,t-rules.predictionStep)||occupies(a,junction,t+rules.predictionStep));
        if(!blocked) break;
        wait+=rules.conflictWindow;
      }
      waits.set(id,wait);
    }
    if(!wait || arrival<rules.minApproach+wait || period-arrival<rules.minApproach+wait) continue;
    timetable.times=times.map((row,i)=>i<index?row:{...row,time:row.time+wait});
    timetable.duration+=wait;
  }
}
