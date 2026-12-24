// @ts-check
import { clamp, CITY_ASPHALT } from '../../../core/math.js';
import { campusGeometry } from '../../../data/campus-survey.js';
const spec=campusGeometry.tunnel;

/** Each bore owns a local centre line. The lower surface continues through
 * the crossing. Only the covered portion supports riders on the upper road.
 * @param {number[]} a @param {number[]} b @param {number} half */
export function underpass([x,z],[u,v],half) {
  const length=Math.hypot(u-x,v-z), dx=(u-x)/length,dz=(v-z)/length;
  const width=half+spec.shoulder;
  const from=spec.apron+spec.ramp, to=length-from;
  if(to<=from) throw Error('Underpass too short for two ramps');
  /** @param {number} d @param {number} side @returns {number[]} */
  const plan=(d,side)=>[x+dx*d-dz*side,z+dz*d+dx*side];
  /** @param {number} px @param {number} pz */
  const station=(px,pz)=>(px-x)*dx+(pz-z)*dz;
  /** @param {number} px @param {number} pz */
  const offset=(px,pz)=>(pz-z)*dx-(px-x)*dz;
  /** @param {number} d */
  function grade(d) {
    const t=clamp((Math.min(d,length-d)-spec.apron)/spec.ramp,0,1);
    return -spec.drop*t*t*(3-2*t);
  }
  /** @param {number} px @param {number} pz @param {number} [margin] */
  function contains(px,pz,margin=0) {
    const d=station(px,pz);
    return d>=spec.apron && d<=length-spec.apron && Math.abs(offset(px,pz))<=width+margin;
  }
  /** @param {number} px @param {number} pz */
  function deck(px,pz) {
    const d=station(px,pz);
    return d>=from && d<=to && Math.abs(offset(px,pz))<=width+spec.wall+1 ? CITY_ASPHALT:null;
  }
  /** @param {readonly number[]} f */
  const across=f=>Math.abs(f[0]*dx+f[2]*dz)<Math.abs(f[2]*dx-f[0]*dz);
  /** @param {number[]} a @param {number[]} b */
  function crosses(a,b) {
    const l=offset(a[0],a[2]),r=offset(b[0],b[2]);
    if(l*r>0 || l===r) return false;
    const d=station(a[0],a[2])+(station(b[0],b[2])-station(a[0],a[2]))*l/(l-r);
    return d>=from && d<=to;
  }
  const cut=[plan(spec.apron,-width),plan(length-spec.apron,-width),plan(length-spec.apron,width),plan(spec.apron,width)];
  return {length,width,half,from,to,plan,station,offset,grade,contains,deck,across,crosses,cut,yaw:-Math.atan2(dz,dx)};
}
