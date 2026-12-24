// @ts-check
import { workshopGates as rules } from '../data/routes.js';
import { along, courseFrame, joinTrack, travelTable } from './geometry.js';

/** @typedef {import('./road-network.js').NetworkEdge} Edge
 * @typedef {{rows:{distance:number,p:number[]}[],length:number,width:number}} Path
 * @typedef {{gateInset:number,rollIn:number}} Approach
 * @typedef {{approach:Approach,minimum:number,maximum:number,gateHalfWidth?:(edge:Edge)=>number}} Network
 * @typedef {[number,string,number|undefined]} Station
 */

/** @param {number[]} a @param {number[]} b */
function turn(a,b) {
  return Math.atan2(Math.abs(a[0]*b[2]-a[2]*b[0]),a[0]*b[0]+a[2]*b[2])*180/Math.PI;
}

/** Measure both sides independently so opposite turns cannot cancel.
 * @param {Path} path @param {number} at @param {number} radius */
function bend(path,at,radius) {
  const mid=courseFrame(path,at).f;
  return turn(courseFrame(path,at-radius).f,mid)+turn(mid,courseFrame(path,at+radius).f);
}

/** @param {Path} path @param {number} at @param {number} sign @param {number} range */
function launchLine(path,at,sign,range) {
  let best=at,score=Infinity;
  for(let i=0;i<=range;i++) {
    const d=at+sign*i;
    const value=bend(path,d,7)+bend(path,d,3)+i*.32;
    if(value<score) { best=d; score=value; }
    if(value<1) break;
  }
  return {at:best,score};
}

/** @param {Path} path @param {number} from @param {number} to */
function slicePath(path,from,to) {
  return travelTable([along(path,from),...path.rows.filter(row=>row.distance>from&&row.distance<to)
    .map(row=>row.p),along(path,to)],path.width);
}

/** Plan in the direction of travel. Road survey boundaries play no part in gate selection.
 * @param {Path} path @param {1|-1} direction @param {number[]} [opposite] Forward stations for reverse sectors. @returns {number[]} */
export function workshopStations(path,direction,opposite) {
  const {length}=path;
  const step=rules.sample;
  const at=(/** @type {number} */ d)=>direction===1?d:length-d;
  const size=Math.ceil(length/step);
  const points=Array.from({length:size+1},(_,i)=>courseFrame(path,at(Math.min(length,i*step))));
  const deltas=points.map((frame,i)=>i?turn(points[i-1].f,frame.f):0);
  const costs=new Float64Array(size+1);
  const rewards=new Float64Array(size+1);
  const radius=Math.ceil(rules.clearance/step);
  let last=-Infinity,angle=0;
  // A short gap between steering inputs belongs to the same S bend.
  function exit() {
    if(angle<rules.corner) return;
    for(let i=last;i<last+rules.merge/step&&i<size;i++) costs[i]+=rules.straight;
    const band=rules.exitBands.find(b=>angle<b.below);
    if(!band) return;
    const {min,max,target}=band;
    for(let i=last+Math.ceil(min/step);i<=last+Math.floor(max/step)&&i<size;i++) {
      const offset=Math.abs((i-last)*step-target);
      rewards[i]=Math.max(rewards[i],Math.min(rules.exitReward,angle*rules.turnWeight)-offset*rules.offsetCost);
    }
  }
  for(let i=1;i<size;i++) {
    const delta=deltas[i];
    if(delta>rules.minDeflection) {
      if((i-last)*step>rules.merge) { exit(); angle=0; }
      last=i;
      angle+=delta;
    }
    let sweep=0;
    for(let j=Math.max(1,i-radius+1);j<=Math.min(size,i+radius);j++) sweep+=deltas[j];
    costs[i]=sweep;
  }
  exit();

  // Minimise the cost of the whole lap, including both end gaps. A long chord
  // across a block or hairpin warrants another visible gate on the detour.
  // Reverse gates may move to the other side of a junction. Keep one
  // stage per original sector, with overlapping search areas on either side.
  const anchors=opposite?.map(d=>length-d).reverse();
  const stages=anchors?anchors.length-1:1;
  let best=new Float64Array(size+1).fill(Infinity);
  best[0]=0;
  /** @type {{start:number,previous:Int32Array}[]} */
  const links=[];
  for(let k=1;k<=stages;k++) {
    const target=anchors?.[k]??0;
    const start=anchors?(k===stages?size:Math.max(1,Math.floor((target-rules.pitch)/step))):1;
    const stop=anchors&&k!==stages?Math.min(size-1,Math.ceil((target+rules.pitch)/step)):size;
    const previous=new Int32Array(stop-start+1);
    const next=anchors?new Float64Array(size+1).fill(Infinity):best;
    for(let i=start;i<=stop;i++) {
      const end=i===size, d=end?length:i*step;
      if(!end&&(d<rules.endGap||length-d<rules.endGap)) continue;
      const [x,,z]=points[i].p;
      const penalty=end?0:Math.min(rules.bendCost,
        costs[i]*rules.bendWeight+Math.max(0,costs[i]-rules.straight)*rules.apexWeight)-rewards[i];
      for(let j=i-1;j>=0;j--) {
        const gap=d-j*step;
        if(gap>rules.longest+rules.spacing+step) break;
        if(gap<(end||!j?rules.endGap:rules.spacing)||!Number.isFinite(best[j])) continue;
        const [u,,v]=points[j].p;
        const chord=Math.sqrt((x-u)**2+(z-v)**2);
        const detour=chord<gap*rules.blockRatio&&gap-chord>rules.blockSaving;
        const cost=best[j]+1+((gap-rules.pitch)/(rules.pitch*rules.pitchTolerance))**2+penalty+
          (detour?rules.detourCost:0)+(gap>rules.longest?rules.longGapCost:0);
        if(cost<next[i]) { next[i]=cost; previous[i-start]=j; }
      }
    }
    links.push({start,previous});
    best=next;
  }
  const result=[length];
  let i=size,k=links.length-1;
  while(i>0) {
    const link=links[k];
    i=link.previous[i-link.start];
    if(i>0) result.push(i*step);
    if(anchors) k--;
  }
  result.push(0);
  return result.reverse();
}

/** Shared lightweight layout for editor, R1 reconstruction and race creation.
 * @param {Edge[]} sections @param {Network} network @param {boolean} [withReverse] */
export function workshopLayout(sections,network,withReverse=true) {
  const first=sections[0],last=sections[sections.length-1];
  const loop=first.from===last.to;
  const {gateInset,rollIn}=network.approach;
  /** @type {number[]} */
  const starts=[];
  /** @type {Path} */
  const stitched=joinTrack(loop?[last,...sections,first]:sections,starts);
  const rows=stitched.rows;
  const from=loop?rows[starts[1]-4].distance:0;
  const to=loop?rows[starts[sections.length+1]-4].distance:stitched.length;
  const length=to-from;
  if(length<network.minimum||length>network.maximum) return null;
  /** @type {Path} */
  const track=loop?slicePath(stitched,from,to):stitched;
  let start=0,finish=length,path=track;
  if(loop) {
    const range=Math.min(rules.loopSearch,Math.floor(length/4));
    const ahead=launchLine(track,0,1,range),behind=launchLine(track,length,-1,range);
    // Test the seam across the join too, since a one-sided tangent can miss the apex.
    const seam=bend(stitched,from,Math.min(7,from,stitched.length-to));
    if(seam>rules.straight||ahead.score>rules.straight||behind.score>rules.straight) {
      const a=launchLine(track,8,1,range),b=launchLine(track,length-8,-1,range);
      start=a.score<=b.score?a.at:b.at;
      const origin=along(track,start);
      path=travelTable([origin,...track.rows.filter(r=>r.distance>start&&r.distance<length).map(r=>r.p),
        ...track.rows.filter(r=>r.distance<start).map(r=>r.p),origin],track.width);
    }
  } else {
    const range=Math.min(rules.endSearch,Math.floor(length*.06));
    start=launchLine(track,gateInset,1,range).at;
    finish=launchLine(track,length-gateInset,-1,range).at;
    path=slicePath(track,start,finish);
  }
  const front=loop?courseFrame(path,path.length-rollIn):courseFrame(track,start-rollIn);
  const back=loop?courseFrame(path,rollIn):courseFrame(track,finish+rollIn);
  const boundaries=sections.map((_,i)=>rows[starts[i+Number(loop)]].distance-from);
  const forward=workshopStations(path,1);
  /** @param {1|-1} direction @returns {Station[]} */
  function stations(direction) {
    const distances=direction===1?forward:workshopStations(path,-1,forward);
    return distances.map(d=>{
      const distance=start+(direction===1?d:path.length-d);
      const pos=loop?distance%length:distance;
      let index=0;
      while(index+1<sections.length&&boundaries[index+1]<=pos) index++;
      const edge=sections[index];
      return [d,edge.name||edge.to,network.gateHalfWidth?.(edge)];
    });
  }
  return {path,front,back,loop,forward:stations(1),reverse:withReverse?stations(-1):[]};
}
