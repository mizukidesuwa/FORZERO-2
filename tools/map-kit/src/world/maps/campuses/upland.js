// @ts-check
import { clamp, mix } from '../../../core/math.js';
import { campusGeometry as style } from '../../../data/campus-survey.js';
import { along, makeCourse, pointDistance, street, streetGapSquared, travelTable } from '../../geometry.js';
import { indexStreets, streetCell } from '../../spatial-grid.js';
import { campusGateStations } from './checkpoints.js';

/** @typedef {import('../../../data/campus-survey.js').Survey} Survey */
/** @typedef {import('../../../data/campus-survey.js').CampusTrail} CampusTrail */

/** @param {CampusTrail} trail */
function trailLine(trail) {
  const raw=street(trail.points,style.trailHalf);
  const stations=trail.points.map(p=>pointDistance(raw,p));
  const count=Math.ceil(raw.length/style.trailSpacing);
  const heights=[];
  /** @type {number[][]} */
  const samples=[];
  for(let i=0,j=1;i<=count;i++) {
    const d=raw.length*i/count;
    while(j<stations.length-1 && stations[j]<d) j++;
    samples.push(along(raw,d));
    heights.push(mix(trail.heights[j-1],trail.heights[j],(d-stations[j-1])/(stations[j]-stations[j-1])));
  }
  return {...trail,path:{...travelTable(samples,style.trailHalf),heights}};
}

/** @param {string} campus @param {ReturnType<typeof trailLine>} line @param {(x:number,z:number)=>number} elevation */
export function trailCourse(campus,{id,name,description,points,gates,path},elevation) {
  // Both directions need a stationary start and run-out before the junction.
  const start=style.runIn, end=path.length-start;
  /** @type {{distance:number,p:number[]}[]} */
  const rows=path.rows;
  const track=travelTable([along(path,start),...rows.filter(r=>r.distance>start && r.distance<end).map(r=>r.p),
    along(path,end)],path.width);
  const spec=gates.map(([index,label],i)=>[!i?0:i===gates.length-1?track.length:pointDistance(track,points[index]),
    label,style.trailGate]);
  // Report ascent from the actual ride surface. Course points remain at
  // ROAD_Y because courseGround applies the elevation at the rider's offset.
  /** @type {[number,number][]} */
  const profile=[];
  let gain=0,loss=0;
  for(const {distance,p:[x,,z]} of track.rows) {
    const y=elevation(x,z);
    const change=y-(profile.at(-1)?.[1]??y);
    gain+=Math.max(change,0);
    loss+=Math.max(-change,0);
    profile.push([distance,y]);
  }
  return Object.assign(makeCourse(id,name,description,track,spec,track.length,
    {campus,absolute:true,gateStations:campusGateStations}),
    {elevation:{profile,gain,loss}});
}

/** @param {number} fraction */
function ease(fraction) {
  const t=clamp(fraction,0,1);
  return t*t*(3-2*t);
}

/**
 * One immutable height grid supplies the renderer, free ride, AI and offline
 * simulations. Roads remain at datum. Only the gravel bed follows the ridge.
 * @param {Survey} survey @param {(x:number,z:number)=>number} natural
 * @param {(x:number,z:number)=>number} vergeScale
 */
export function upland(survey,natural,vergeScale) {
  const {hills,cascade,pavilions}=survey;
  const trails=survey.trails.map(trailLine);
  const step=survey.hillStep, reach=style.trailHalf+style.trailBlend;
  const index=indexStreets(trails.map(t=>t.path),reach);
  /** @param {number} x @param {number} z @param {number} [extra] */
  function gravel(x,z,extra=0) {
    if(!index.has(streetCell(x,z))) return false;
    if(!extra) return Math.abs(sample(x,z,'offset'))<=style.trailHalf;
    return index.get(streetCell(x,z))?.some(s=>streetGapSquared(s,x,z)<=(s.path.width+extra)**2)??false;
  }
  /** @param {number} x @param {number} z */
  function grade(x,z) {
    let nearest=reach*reach, offset=reach, target=0;
    for(const s of index.get(streetCell(x,z))??[]) {
      const d2=streetGapSquared(s,x,z);
      if(d2>=nearest) continue;
      nearest=d2;
      const dx=x-s.x,dz=z-s.z;
      const t=clamp((dx*s.dx+dz*s.dz)*s.ratio,0,1);
      target=mix(s.path.heights[s.row-1],s.path.heights[s.row],t);
      offset=(dz*s.dx-dx*s.dz<0?-1:1)*Math.sqrt(d2);
    }
    const blend=ease((Math.abs(offset)-style.trailHalf)/style.trailBlend);
    let y=mix(target,natural(x,z),blend);
    for(const {center:[px,pz],y:level} of pavilions) {
      const r=Math.hypot(px-x,pz-z);
      if(r<style.terraceRadius) y=mix(level,y,ease((r-style.terraceFlat)/(style.terraceRadius-style.terraceFlat)));
    }
    // Cut the bed down to the water plane. The ledges cover the bank seam.
    for(let i=1;i<cascade.length;i++) {
      const a=cascade[i-1], b=cascade[i];
      if(z<a.z || z>b.z) continue;
      const t=(z-a.z)/(b.z-a.z);
      const gap=Math.abs(x-mix(a.x,b.x,t))-mix(a.half,b.half,t);
      const bed=Math.max(0,mix(a.y,b.y,t)-style.channelDepth);
      y=mix(bed,y,ease((gap+step*.5)/style.channelBlend));
      break;
    }
    // At the foot the creek is level. Clear the full triangles spanning
    // the bank, including the last sloping reach above the still water.
    if(cascade.some(p=>p.y===0 && Math.hypot(x-p.x,z-p.z)<p.half+step*2)) y=0;
    return {x,y:y>0?y*vergeScale(x,z):0,z,offset};
  }
  const stream=[...cascade.map(p=>[p.x-p.half,p.z]),...cascade.slice().reverse().map(p=>[p.x+p.half,p.z])];
  if(stream.length) stream.push(stream[0]);
  const xs=hills.flatMap(h=>[h.x-h.rx,h.x+h.rx]),zs=hills.flatMap(h=>[h.z-h.rz,h.z+h.rz]);
  for(const {points} of trails) for(const [x,z] of points) { xs.push(x); zs.push(z); }
  const left=Math.min(...xs)-reach, top=Math.min(...zs)-reach;
  const nx=Math.ceil((Math.max(...xs)+reach-left)/step),nz=Math.ceil((Math.max(...zs)+reach-top)/step);
  const grid=Array.from({length:nx+1},(_,i)=>Array.from({length:nz+1},(_,j)=>grade(left+i*step,top+j*step)));
  // A forward/backward distance transform removes spikes between opposing
  // bends. Never raise an existing pavement, stream bed or zero-height verge.
  const rise=style.hillsideGrade*step;
  for(const dir of [1,-1]) {
    for(let i=dir>0?0:nx;i>=0 && i<=nx;i+=dir) for(let j=dir>0?0:nz;j>=0 && j<=nz;j+=dir) {
      const node=grid[i][j];
      if(!node.y) continue;
      node.y=Math.min(node.y,(grid[i-dir]?.[j].y??0)+rise,(grid[i][j-dir]?.y??0)+rise,
        (grid[i-dir]?.[j-dir]?.y??0)+rise*Math.SQRT2,(grid[i-dir]?.[j+dir]?.y??0)+rise*Math.SQRT2);
    }
  }
  /** @param {number} x @param {number} z @param {'y'|'offset'} field */
  function sample(x,z,field) {
    const u=(x-left)/step,v=(z-top)/step;
    if(!(u>=0 && v>=0 && u<nx && v<nz)) return field==='y'?0:reach;
    const i=Math.floor(u),j=Math.floor(v),s=u-i,t=v-j;
    const a=grid[i][j][field],c=grid[i+1][j+1][field];
    const b=(s<t?grid[i][j+1]:grid[i+1][j])[field];
    if(field==='offset' && Math.min(Math.abs(a),Math.abs(b),Math.abs(c))>style.trailHalf) return reach;
    // Same NW–SE diagonal as Shape.quad, including cells beside a terrace.
    return s<t ? a*(1-t)+b*(t-s)+c*s : a*(1-s)+b*(s-t)+c*t;
  }
  /** @param {number} x @param {number} z */
  function elevation(x,z) {
    return sample(x,z,'y');
  }
  return {trails,stream,gravel,grid,elevation};
}
