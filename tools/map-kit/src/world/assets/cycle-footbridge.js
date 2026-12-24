// @ts-check
import { CITY_ASPHALT, clamp } from '../../core/math.js';
import { cycleBridgeStyle as style } from '../../data/map-authoring.js';

/** @typedef {{x:number,z:number,yaw:number,span:number}} BridgePlacement */
/** @typedef {ReturnType<typeof createCycleFootbridge>} CycleFootbridge */
/** @param {BridgePlacement} spec @param {(x:number,z:number)=>number} [ground] */
export function createCycleFootbridge({x,z,yaw,span}, ground=()=>0) {
  const c=Math.cos(yaw), s=Math.sin(yaw), half=span/2, w=style.halfWidth, run=style.rampLength;
  /** @param {number} u @param {number} y @param {number} v */
  const point=(u,y,v)=>[x+c*u+s*v,y,z-s*u+c*v];
  /** @param {number} u @param {number} v */
  const floor=(u,v)=>{const [px,,pz]=point(u,0,v);return ground(px,pz)+CITY_ASPHALT;};
  const feet=[floor(-half,run),floor(half,run)];
  const top=Math.max(...feet,floor(0,0))+style.height;
  /** @param {number} side @param {number} v */
  function height(side,v) {
    // The turning platform is level. Both ramp feet meet their own ground level.
    const t=clamp((v-w)/(run-w),0,1);
    return top+(feet[side<0?0:1]-top)*t;
  }
  /** @param {number} px @param {number} pz @param {number} [margin] */
  function deckAt(px,pz,margin=0) {
    const dx=px-x,dz=pz-z, v=dx*s+dz*c, u=dx*c-dz*s;
    if(v < -w-margin || v > run+margin || Math.abs(u)>half+w+margin) return null;
    if(v<=w+margin || Math.abs(Math.abs(u)-half)<=w+margin) return height(Math.sign(u),v);
    return null;
  }
  /** @param {number} px @param {number} pz */
  function landingAt(px,pz) {
    const dx=px-x,dz=pz-z,v=dx*s+dz*c;
    if(v<run || v>run+4) return false;
    return Math.abs(Math.abs(dx*c-dz*s)-(half-.9*(v-run)/4))<=w;
  }
  const piers=[-half,half].flatMap(u=>[0,run*.48].map(v=>{
    const [x,,z]=point(u,0,v);
    return {x,z,low:ground(x,z),high:height(Math.sign(u),v)-.26,width:.72,depth:1.02};
  }));
  return {half,w,run,yaw,top,ground,point,height,deckAt,landingAt,piers};
}

/** @param {CycleFootbridge} bridge
 * @param {{scenery:Pick<import('../../core/shape.js').Shape,'quad'|'box'|'tube'>, footprint?:(x:number,z:number,w:number,d:number,yaw:number,top:number)=>void, insetPiers?:boolean}} sinks */
export function emitCycleFootbridge(bridge,{scenery,footprint,insetPiers=false}) {
  const {half,w,run,point,height,top,yaw,ground}=bridge;
  const {steel,concrete,deck,accent}=style;
  /** @param {number[]} a @param {number[]} b @param {number} radius @param {string} color */
  const beam=(a,b,radius,color)=>scenery.tube(a,b,radius,radius,color,5);
  /** @param {number} u0 @param {number} u1 @param {number} v0 @param {number} v1 @param {number} h0 @param {number} h1 */
  function slab(u0,u1,v0,v1,h0,h1) {
    const a=point(u0,h0,v0), b=point(u0,h1,v1), c=point(u1,h1,v1), d=point(u1,h0,v0);
    /** @param {number[]} p */
    const lower=([x,y,z])=>[x,y-.26,z];
    scenery.quad(a,b,c,d,deck);
    scenery.quad(lower(d),lower(c),lower(b),lower(a),steel,[0,-1,0]);
    for(const [p,q] of [[a,b],[b,c],[c,d],[d,a]]) {
      const dx=q[0]-p[0], dz=q[2]-p[2], length=Math.hypot(dx,dz);
      scenery.quad(p,lower(p),lower(q),q,concrete,[-dz/length,0,dx/length]);
    }
  }
  /** @param {number} u @param {number} v @param {number} du @param {number} dv @param {number} h0 @param {number} h1 */
  function rail(u,v,du,dv,h0,h1) {
    const n=Math.ceil(Math.hypot(du,dv)/2.4);
    for(const h of [.48,1.12]) beam(point(u,h0+h,v),point(u+du,h1+h,v+dv),h>1?.065:.033,h>1?accent:steel);
    for(let i=0;i<=n;i++) {
      const t=i/n,at=h0+(h1-h0)*t;
      beam(point(u+du*t,at,v+dv*t),point(u+du*t,at+1.13,v+dv*t),.048,steel);
    }
  }
  slab(-half-w,half+w,-w,w,top,top);
  rail(-half-w,-w,2*(half+w),0,top,top);
  rail(-half+w,w,2*(half-w),0,top,top);
  // Paired longitudinal girders and open V bracing keep the road span legible from below.
  for(const v of [-w+.10,w-.10]) {
    scenery.box(point(0,top-.56,v),[2*half+.5,.20,.22],steel,yaw);
    for(let i=0;i<10;i++){
      const u=half*(i/5-1), next=u+half/5;
      beam(point(u,top-.24,v),point((u+next)/2,top-.59,v),.071,steel);
      beam(point((u+next)/2,top-.59,v),point(next,top-.24,v),.071,steel);
    }
  }
  for(const side of [-1,1]) {
    const u=side*half, foot=height(side,run);
    slab(u-w,u+w,w,run,top,foot);
    const landing=[[u-w,run],[u-w-side*.9,run+4],[u+w-side*.9,run+4],[u+w,run]]
      .map(([a,b])=>{const [x,,z]=point(a,0,b);return [x,ground(x,z)+CITY_ASPHALT+.002,z];});
    scenery.quad(landing[0],landing[1],landing[2],landing[3],'#d1c5ac');
    rail(u+side*w,-w,0,2*w,top,top);
    for(const edge of [-w,w]) rail(u+edge,w,0,run-w,top,foot);
    for(const v of [run-2,run-1]){
      const h=height(side,v);
      scenery.box(point(u,h+.014,v),[2*w-.33,.025,.12],accent,yaw);
    }
  }
  for(const {x,z,low,high,width,depth} of bridge.piers){
    if(insetPiers){
      const capTop=high-.015, capBot=high-.42, pierBase=low-.35;
      scenery.box([x,(capBot+pierBase)/2,z],[width,Math.max(.05,capBot-pierBase),depth],concrete,yaw);
      scenery.box([x,(capTop+capBot)/2,z],[2*w-.20,capTop-capBot,depth+.08],steel,yaw);
    } else {
      scenery.box([x,(high+low)/2,z],[width,high-low,depth],concrete,yaw);
      scenery.box([x,high-.21,z],[2*w-.20,.42,depth],steel,yaw);
    }
    footprint?.(x,z,width,depth,yaw,high);
  }
}
