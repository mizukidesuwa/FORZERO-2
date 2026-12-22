// Both flags on Euston Road represent one choice of destinations.
import { busFlags, londonLines } from '../../../FORZERO-6/src/data/bloomsbury-traffic.js';
import { ROAD_Y } from '../../../FORZERO-6/src/core/math.js';
import { timetable } from '../../../FORZERO-6/src/world/traffic-timetable.js';
import { commuteRules } from '../../../FORZERO-6/src/data/commute.js';

const line=londonLines.find(l=>l.route===390);
const names=['尤斯顿路西站','尤斯顿路中站','尤斯顿路东站'];
export const londonStops=line.stops.map((_,i)=>({
  name:'390 '+names[i], x:busFlags[i*2][0], z:busFlags[i*2][1], id:'390-'+i
}));
export const flagRadius=9;

export function londonBus(revision,provider,traffic) {
  const stops=londonStops, paths=[], schedules=[], trips=[];
  const shelters=busFlags.map(([x,z],i)=>[x,z,Math.floor(i/2)]);
  const at=line.stops.map(([x,z])=>line.points.findIndex(([a,b])=>a===x && b===z));
  const model=traffic.templates.find(t=>t.kind==='bus' && t.speed===line.speed && t.lane===-line.lane);
  function platform(i,dir) {
    const [x,z]=busFlags[2*i+(dir<0?1:0)];
    const [u,v]=line.points[at[i]-1], [a,b]=line.points[at[i]+1];
    const heading=Math.atan2(dir*(b-v),dir*(a-u));
    const px=x+2*Math.cos(heading), pz=z+2*Math.sin(heading);
    return [px,ROAD_Y+provider.rideElevation(px,pz),pz,heading];
  }
  for (let start=0;start<stops.length;start++) for (let end=0;end<stops.length;end++) {
    if (start===end) continue;
    const dir=Math.sign(end-start), legs=[];
    let duration=0,length=0;
    for (let i=start;i!==end;i+=dir) {
      const rows=[];
      let distance=0;
      for (let j=at[i];;j+=dir) {
        const [x,z]=line.points[j], [u,v]=line.points[j-1], [a,b]=line.points[j+1];
        const k=dir*line.lane/Math.hypot(a-u,b-v);
        const p=[x+(b-v)*k,0,z-(a-u)*k], prev=rows.at(-1)?.p;
        if (prev) distance+=Math.hypot(p[0]-prev[0],p[2]-prev[2]);
        rows.push({p,distance});
        if (j===at[i+dir]) break;
      }
      const schedule=timetable({rows,length:distance,width:line.lane},line.speed,1,0);
      const arrival=duration+schedule.duration;
      legs.push({path:paths.length,times:schedules.length,stop:i+dir,begin:duration,
        arrival,offset:length,drop:platform(i+dir,dir),period:schedule.period});
      paths.push(rows.flatMap(r=>[r.distance,...r.p]));
      schedules.push(schedule.times.flatMap(r=>[r.time,r.distance]));
      duration=arrival+commuteRules.stopSeconds;
      length+=distance;
    }
    trips.push({start,end,legs,waiting:platform(start,dir),duration,length,span:length});
  }
  return {id:'bloomsbury',revision,rules:{radius:flagRadius,wait:0,model:model.model,halfLength:model.halfL},
    stops,shelters,paths,schedules,trips};
}
