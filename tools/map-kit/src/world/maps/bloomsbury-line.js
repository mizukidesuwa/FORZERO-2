// @ts-check
import { climateAt } from '../../data/weather.js';
import { courseFrame } from '../geometry.js';

/** Cache the two street edges once per race, including the scene's lamps
 * and gate posts. Stop at the first obstruction even if the opposite side
 * of the obstacle is also paved.
 * @param {import('./bloomsbury-layout.js').Layout['paved']} paved
 * @param {ReturnType<typeof import('../geometry.js').travelTable>} path
 * @param {Pick<ReturnType<typeof import('../query.js').createWorldQuery>,'buildingAt'|'treeBlocks'>} query
 * @param {{front:number,rear:number,halfWidth:number}} body
 * @param {string} weather */
export function prepareLondonLine(paved,path,query,body,weather) {
  const count=Math.ceil(path.length*2);
  const left=new Float32Array(count+1).fill(-1),right=left.slice();
  const turn=new Float32Array(count+1);
  const edge=body.halfWidth+.16;

  /** @param {number} i @param {number} sign */
  function room(i,sign) {
    const widths=sign<0?left:right;
    if(widths[i]>=0) return widths[i];
    const d=i*.5,{p,side}=courseFrame(path,d);
    const a=courseFrame(path,d-2).f,b=courseFrame(path,d+2).f;
    turn[i]=Math.min(1,Math.hypot(a[0]-b[0],a[2]-b[2]));
    let width=0;
    for(let k=1;k<=12;k++) {
      const x=p[0]+side[0]*sign*k*.25,z=p[2]+side[2]*sign*k*.25;
      if(!paved(x,z,-edge)||query.treeBlocks(x,z,edge)||query.buildingAt(x,z,edge)) break;
      width=k*.25;
    }
    widths[i]=width;
    return width;
  }

  /** Keep the verified starting grid. On approach reserve the full vehicle
   * length, then narrow the line progressively before a bend or pinch point.
   * @param {number} progress @param {number} offset @param {number} seconds */
  return function limitLane(progress,offset,seconds) {
    if(progress<0||offset===0) return offset;
    const wet=weather==='cycle'?climateAt(seconds).wetness:weather==='rain'?1:0;
    const sign=Math.sign(offset);
    const first=Math.max(0,Math.floor((progress-body.rear-2)*2));
    const last=Math.min(count,Math.ceil((progress+body.front+5+wet*2)*2));
    let limit=3,bend=0;
    for(let i=first;i<=last;i++) {
      const delta=i*.5-progress;
      const gap=Math.max(0,delta-body.front,-delta-body.rear);
      limit=Math.min(limit,room(i,sign)+gap*(delta>0?.3-.1*wet:.5));
      bend=Math.max(bend,turn[i]-gap/(delta>0?5+wet*2:2));
    }
    const swing=1-bend*(.16+.2*body.halfWidth+.16*wet);
    return sign*Math.min(Math.abs(offset)*swing,Math.max(0,limit-.18*wet));
  };
}
