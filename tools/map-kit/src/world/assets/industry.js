// @ts-check
import { faceNormal, localModel } from './local-model.js';
import { tint } from '../../core/math.js';
import { rockFaces } from '../../data/industry.js';

/** @typedef {import('./local-model.js').Site} Site */
/** @typedef {Pick<import('../../core/shape.js').SceneShape, 'triangle'|'tube'|'box'>} Mesh */
/** @typedef {{scenery:Mesh, footprint?:(x:number,z:number,width:number,depth:number,yaw:number,height:number)=>void}} Sinks */

/** One transform for solid parts, inclined belts and the footprint pass.
 * @param {Site} spec @param {Sinks} sinks */
function placement(spec,sinks) {
  /** @param {number[]} a @param {number[]} b @param {number[]} t @param {string|number[]} color */
  function facet(a,b,t,color) {
    sinks.scenery.triangle(a,b,t,color,faceNormal(a,b,t));
  }
  return {...localModel(spec,sinks),facet};
}

/** Closed stepped cut. The foot faces +Z. The top has a narrow turf cap.
 * @param {Site} spec @param {Sinks} sinks @returns {void} */
export function emitRockBench(spec,sinks) {
  const {p,solid,facet}=placement(spec,sinks);
  const {cuts,steps,strata,cap,shelf}=rockFaces;
  /** @param {number} i */
  function profile(i) {
    const u=24*i/cuts-12;
    return steps.map(([d,h],j)=>{
      const edge=j>0 && j<steps.length-1;
      return p(u,h*(1+.095*Math.sin(1.8*i)+.046*Math.cos(i*3.1)),d+(edge?.22*Math.cos(i*2.2+j):0));
    });
  }
  let a=profile(0);
  for(let i=1;i<=cuts;i++) {
    const b=profile(i);
    for(let j=1;j<steps.length;j++) {
      const color=j===steps.length-1?cap:j%2===0?shelf:strata[(j+Math.floor(i/2))%strata.length];
      facet(a[j-1],b[j-1],b[j],color);
      facet(a[j-1],b[j],a[j],tint(color,.96+.07*Math.cos(i*3.8)));
    }
    const last=a.length-1;
    const l=p(24*(i-1)/cuts-12,-.35,-4.5),r=p(24*i/cuts-12,-.35,-4.5);
    facet(a[last],b[last],r,strata[0]);
    facet(a[last],r,l,strata[1]);
    if(i===1 || i===cuts) {
      for(let j=1;j<=last;j++) {
        if(i===1) facet(l,a[j-1],a[j],strata[j%strata.length]);
        else facet(r,b[j],b[j-1],strata[j%strata.length]);
      }
    }
    a=b;
  }
  solid(0,0,24,9,7.95);
}

/** A rising covered conveyor above its trestles and three storage silos.
 * @param {Site} spec @param {Sinks} sinks @returns {void} */
export function emitTransferPlant(spec,sinks) {
  const {p,box,solid,k}=localModel(spec,sinks);
  const steel='#5f635f', paint='#bb7138', grade=3.2/11;
  box([0,-.16,0],[51,1.32,19],'#817569');
  solid(0,0,51,19,15.2);
  for (let i=0;i<4;i++) {
    const h=3+i*3.2;
    for(const side of [-1,1]) {
      box([-21+i*11,h*.5,side*1.2],[.48,h,.48],steel);
      if(i>0) box([-26.5+i*11,h*.5,side*1.2],[Math.hypot(h-1,11),.32,.32],steel,0,Math.atan2(h-1,11));
    }
  }
  // Follow the trestle tops and terminate both layers inside the first silo.
  const beltX=-5.1, beltH=3+(beltX+21)*grade, pitch=Math.atan(grade);
  box([beltX,beltH,0],[34.5,1.6,3.1],paint,0,pitch);
  box([beltX,beltH+.88,0],[34.5,.19,3.5],'#545856',0,pitch);
  for(let i=0;i<3;i++) {
    const u=11+i*5;
    sinks.scenery.tube(p(u,.48,0),p(u,14,0),2.33*k,2.33*k,'#c6bba9',10,true);
    sinks.scenery.tube(p(u,14,0),p(u,15.2,0),2.48*k,.22*k,'#6b7679',10,true);
    sinks.scenery.tube(p(u,11,0),p(u,11.6,0),2.4*k,2.4*k,paint,10,false);
  }
}

/** Gantry feet are independent, leaving both approaches open.
 * @param {Site} spec @param {Sinks} sinks @returns {void} */
export function emitPortalCrane(spec,sinks) {
  const {box,solid}=localModel(spec,sinks);
  const ochre='#c88239';
  for(const dx of [-5,5])for(const dz of [-4,4]) {
    box([dx,9,dz],[.84,18,.94],ochre);
    box([dx,.8,dz],[1.6,1.6,3.3],'#454e54');
    solid(dx,dz,1.6,3.3,18);
  }
  for(const dx of [-5,5]) box([dx,18,0],[1.4,1.5,13],ochre);
  for(const dz of [-4,4]) {
    box([-5,19.6,dz],[29,1.73,1.33],ochre);
    box([0,11,dz],[16,.4,.4],ochre,0,.95);
    for(const dx of [-16,-12]) box([dx,15,dz],[.07,8,.07],'#373b3d');
  }
  box([-14,11,0],[5,.75,9],'#b89861');
  box([4,16,5.08],[3,3,3],'#566e78');
}

/** Continuous high windows under five north-light roof bays.
 * @param {Site} spec @param {Sinks} sinks @returns {void} */
export function emitSawtoothHall(spec,sinks) {
  const {p,box,solid,facet}=placement(spec,sinks);
  const color='#a26a54', h=7.2;
  box([0,3,0],[25,8.4,12],color);
  box([0,.4,0],[25.3,1.4,12.35],'#674842');
  solid(0,0,25.3,12.35,9.6);
  for(const d of [-6.04,6.04]) {
    box([0,4.9,d],[24.35,3.3,.12],'#516970');
    box([0,3.23,d],[24.56,.18,.23],'#c6b6a1');
  }
  for(let i=0;i<5;i++) {
    const u=i*5-12.5;
    for(const d of [-6,6]) {
      const t=[p(u,h,d),p(u+5,h,d),p(u+4,h+2.4,d)];
      if(d<0)t.reverse();
      facet(t[0],t[1],t[2],color);
      box([u+.16,3.8,d],[.26,7,.28],'#b6af9e');
      box([u+2.5,4.9,d],[.12,3.3,.28],'#8d918e');
    }
    box([u+2,h+1.17,0],[4.73,.17,12.65],'#536a71',0,.54);
    box([u+4.5,h+1.18,0],[2.68,.13,12.47],'#9bb7bd',0,-1.176);
  }
}

/** Mitred timber leaves meet at the origin. Place the centre at water level.
 * @param {Site} spec @param {Sinks} sinks @returns {void} */
export function emitLockGate(spec,sinks) {
  const {box,solid}=localModel(spec,sinks);
  for(const side of [-1,1]) {
    const u=side*6, turn=side*-.26,d=6*Math.tan(.26);
    box([u,-.34,d],[12.7,2.3,.58],'#423b33',turn);
    box([u+side*3,.96,d*1.5],[19,.4,.47],'#e4dcca',turn);
    for(const i of [-4,-1,2,5]) box([u+i,.28,d+side*i*Math.tan(.26)],[.35,2.3,.68],'#302d28',turn);
    box([side*12.3,.74,d*2],[.78,2.5,.8],'#dad2be');
    solid(u,d,12.7,.68,1.43,turn);
    solid(u+side*3,d*1.5,19,.47,1.16,turn);
    solid(side*12.3,d*2,.78,.8,1.99);
  }
}
