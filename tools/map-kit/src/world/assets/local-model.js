// @ts-check
import { cross, normalize, subtract } from '../../core/math.js';

/** @typedef {{x:number,z:number,y?:number,yaw?:number,scale?:number,collides?:boolean}} Site */
/** @typedef {(x:number,z:number,width:number,depth:number,yaw:number,top:number)=>void} Footprint */

/** Local metres. Positive yaw takes +X towards -Z. Directions have no translation or scale.
 * @param {Site} site */
export function localFrame({x,z,y=0,yaw=0,scale:k=1}) {
  if (!Number.isFinite(k) || k<=0) throw new RangeError('scale must be positive and finite');
  const c=Math.cos(yaw), s=Math.sin(yaw), ck=c*k, sk=s*k;
  /** @param {number} u @param {number} h @param {number} d */
  const p=(u,h,d)=>[x+u*ck+d*sk,y+h*k,z-u*sk+d*ck];
  /** @param {number} u @param {number} h @param {number} d */
  const direction=(u,h,d)=>[u*c+d*s,h,d*c-u*s];
  /** Sample terrain in the caller's height system. An offset sampler stays relative.
   * @param {number} u @param {number} d @param {((x:number,z:number)=>number)|undefined} sample */
  function ground(u,d,sample) {
    const [px,,pz]=p(u,0,d);
    return sample?sample(px,pz):0;
  }
  return {p,direction,ground,k};
}

/** Right-handed winding, flat shading. Keep custom normals for stylised surfaces.
 * @param {number[]} a @param {number[]} b @param {number[]} c */
export function faceNormal(a,b,c) {
  return normalize(cross(subtract(b,a),subtract(c,a)));
}

/** The same transform is used by the visual and collision passes.
 * @param {Site} site
 * @param {{scenery:Pick<import('../../core/shape.js').Shape,'box'>,footprint?:Footprint}} sinks */
export function localModel(site,{scenery,footprint}) {
  const frame=localFrame(site), {p,k}=frame, yaw=site.yaw??0;
  /** @param {number[]} center @param {number[]} size @param {string} color */
  function box([u,h,d],[w,b,l],color,turn=0,roll=0) {
    scenery.box(p(u,h,d),[w*k,b*k,l*k],color,yaw+turn,roll);
  }
  /** @param {number} u @param {number} d @param {number} w @param {number} l @param {number} h */
  function solid(u,d,w,l,h,turn=0) {
    if (!site.collides || !footprint) return;
    const [cx,top,cz]=p(u,h,d);
    footprint(cx,cz,w*k,l*k,yaw+turn,top);
  }
  return {...frame,box,solid};
}
