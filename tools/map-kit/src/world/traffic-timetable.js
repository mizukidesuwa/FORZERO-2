// @ts-check
import { clamp,mix } from '../core/math.js';
import { commuteRules as rules } from '../data/commute.js';
import { courseDirection } from './geometry.js';
/** @typedef {{length:number,rows:{p:number[],distance:number}[],width:number}} Path */
/** All riders on a line share a monotone distance/time table. The dwell
 * is a repeated distance, so seeking in a replay needs no mutable AI clock.
 * @param {Path} path @param {number} speed @param {number} [stop] @param {number} [dwell] */
export function timetable(path,speed,stop,dwell=rules.stopSeconds) {
  const count=Math.ceil(path.length/rules.pitch),step=path.length/count;
  const station=stop?Math.round(count*stop):-1;
  const times=[{time:0,distance:0}];
  const a=[0,0,0], b=[0,0,0], scratch=[0,0,0];
  let time=0;
  for(let i=1;i<=count;i++) {
    const d=i*step;
    courseDirection(path,d-rules.pitch,false,a,scratch);
    courseDirection(path,d+rules.pitch,false,b,scratch);
    const bend=clamp(a[0]*b[0]+a[2]*b[2],0,1);
    const braking=station<0?1:Math.min(1,Math.sqrt(Math.abs(i-.5-station)*step/rules.brakingDistance));
    time+=step/(speed*Math.min(braking,mix(rules.bendScale,1,bend)));
    times.push({time,distance:d});
    if(i===station) times.push({time:time+=dwell,distance:d});
  }
  return {times,duration:time,period:time+rules.reentry/speed};
}
