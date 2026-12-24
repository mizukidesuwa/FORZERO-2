// @ts-check
import { clamp,lerpPoint } from '../core/math.js';

export const arcade=Object.freeze({duration:21,phone:16.4,cut:4.2,reverse:9.7,out:18.7,face:.618,
  offset:.635,center:1.355,
  pads:Array.from({length:8},(_,i)=>{
    const angle=(i<4?-5-i*2:-3+(i-4)*2)*Math.PI/8;
    return [1.355+.42*Math.sin(angle),.42*Math.cos(angle)];
  }),
  mint:'#56ffdc',gold:'#ffbf57',pink:'#ff688d',blue:'#70b9ff',dark:'#14192e'});
/** Motion keyframes only. -1 is the resting pose, -2 the deliberate miss.
 * @type {number[][][]} */
const takes=[
  [[0,-1,-1],[2.2,-1,-1],[3.25,0,4],[4,1,5],[4.66,2,6],[5.27,3,7],[5.85,7,3],[6.4,6,2],
   [7.1,1,5],[7.7,0,4],[8.3,3,6],[8.83,2,7],[9.49,1,4],[10.1,0,5],[10.7,1,6],[11.15,2,7],
   [11.6,3,4],[12.1,7,0],[12.62,6,1],[13.11,3,7],[13.58,2,6],[14.08,1,-2],[14.68,0,4],[15.33,2,7],[16,1,5]],
  [[0,-1,-1],[1.52,-1,-1],[2.45,1,6],[3.16,2,5],[3.94,3,4],[4.59,0,7],[5.22,1,6],[5.77,2,5],
   [6.32,6,1],[6.91,7,0],[7.5,3,4],[8,2,5],[8.55,1,6],[9.06,0,7],[9.6,3,4],[10.17,2,7],[10.71,1,6],
   [11.25,0,5],[11.74,1,4],[12.29,2,5],[12.78,3,6],[13.24,7,2],[13.7,6,1],[14.1,-2,5],[14.7,1,6],[15.29,3,4],[16,2,7]],
];
/** @param {number} n */
function ease(n) { const x=clamp(n,0,1);return x*x*(3-2*x); }
/** @param {number} id @param {number} s */
function grip(id,s) {
  if(id===-1)return [.163,.807,.223*s];
  if(id===-2)return [.39,1.38,.516*s];
  const [y,z]=arcade.pads[id];
  return [arcade.face-.045,y,z];
}
/** @param {number} t @param {boolean} replay @param {boolean} [partner] */
export function arcadePose(t,replay,partner=false) {
  const frames=takes[replay?1:0];
  const phone=partner?0:ease((t-arcade.phone)/1.04);
  /** @type {{pad:number,age:number,key:number}[]} */
  const hits=[];
  const hands=[-1,1].map(s=>{
    const col=s===-1?1:2,when=t-((s===1)!==replay?.18:0);
    let i=0;
    while(i+1<frames.length&&frames[i+1][0]<=when)i++;
    const a=frames[i],b=frames[Math.min(i+1,frames.length-1)];
    const p=a===b?0:clamp((when-a[0]-.045)/(b[0]-a[0]-.075),0,1);
    const pad=partner&&a[col]===-2?col+2:a[col];
    const u=grip(pad,s),v=grip(partner&&b[col]===-2?col+2:b[col],s);
    const point=lerpPoint(u,v,ease(p));
    const sweep=a[col]>=0&&b[col]>=0&&Math.sign(u[2])!==Math.sign(v[2]);
    point[0]-=Math.sin(p*Math.PI)*(sweep?.028:.135);
    if(sweep)point[1]+=s<0?.11*Math.sin(p*Math.PI):-.1*Math.sin(p*Math.PI);
    if(pad>=0&&Math.abs(pad-b[col])===1&&!sweep){
      const dy=point[1]-arcade.center,z=point[2],r=.42/Math.hypot(dy,z);
      point[1]=arcade.center+dy*r;point[2]=z*r;
      point[0]=arcade.face-.045;
    }
    if(pad>=0&&when-a[0]<.26&&Math.hypot(point[0]-u[0],point[1]-u[1],point[2]-u[2])<.049)
      hits.push({pad,age:when-a[0],key:col*100+i});
    if(partner)return lerpPoint(point,[.15,.87,.24*s],ease((t-16.55)/1.1));
    return lerpPoint(point,s===1?[.29,1.228,.329]:[.10,.8,-.20],phone);
  });
  const weight=(hands[0][2]+hands[1][2])*.24+.025*Math.sin(t*3.8);
  const dip=.018+.018*Math.cos(t*5.6)+.063*ease((t-13.7)/.6)*(1-ease((t-14.3)/.73));
  return {partner,hands,hits,weight,dip,turn:-weight*1.6-.63*phone+(partner?.67*ease((t-17.8)/1.1):0),look:-.17*Math.cos(t*3)-.63*phone,phone};
}
