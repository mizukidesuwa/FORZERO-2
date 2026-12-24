// @ts-check
import { clamp } from '../core/math.js';
import { onlineContactRules,trafficRules } from '../data/traffic.js';

const rules=trafficRules.impact;
/** @typedef {{position:number[],vehicle:string,heading:number,speed:number,contactDrift?:number[]|null,
 *    trafficKick?:{position:number[],x:number,z:number,lift:number}|null}} Rider */

/** Resolve only the approaching component of relative speed. The road user's
 * trajectory stays on its timetable. The rider receives the mass-weighted
 * impulse, with limited friction tangential to the surface.
 * @param {Rider} rider @param {{kind?:string,halfL?:number}} actor
 * @param {number} vx @param {number} vz @param {number} nx @param {number} nz
 * @param {boolean} supported @returns {boolean} */
export function trafficImpact(rider,actor,vx,vz,nx,nz,supported) {
  const fx=Math.cos(rider.heading),fz=Math.sin(rider.heading);
  const old=rider.trafficKick?.position===rider.position?rider.trafficKick:null;
  const dx=vx-rider.speed*fx-(old?.x??0)-(rider.contactDrift?.[0]??0);
  const dz=vz-rider.speed*fz-(old?.z??0)-(rider.contactDrift?.[1]??0);
  const closing=dx*nx+dz*nz;
  if(closing<rules.minimumApproach) return false;
  const kind=actor.kind??((actor.halfL??0)>rules.busLength?'bus':'car');
  const masses=/** @type {Record<string,number>} */(rules.mass);
  const other=masses[kind]??masses.car;
  const bodies=onlineContactRules.bodies;
  const mass=(bodies[/** @type {keyof typeof bodies} */(rider.vehicle)]??bodies.bike).mass;
  const normal=closing*(1+rules.restitution)*other/(mass+other);
  const friction=clamp(dz*nx-dx*nz,-normal*rules.friction,normal*rules.friction);
  const ux=(old?.x??0)+normal*nx-friction*nz;
  const uz=(old?.z??0)+normal*nz+friction*nx;
  const longitudinal=ux*fx+uz*fz;
  // Separate rolling speed from sideways/backwards travel. A backwards
  // throw decays on contact with the ground instead of engaging reverse.
  const rolling=clamp(rider.speed+longitudinal,Math.min(0,rider.speed),Math.max(rider.speed,rules.maxRolling));
  const x=ux-(rolling-rider.speed)*fx,z=uz-(rolling-rider.speed)*fz;
  rider.speed=rolling;
  const factor=Math.min(1,rules.maxThrow/Math.max(.001,Math.hypot(x,z)));
  const lift=supported && normal>=rules.launchThreshold?
    Math.min(rules.maxLift,rules.baseLift+(normal-rules.launchThreshold)*rules.liftScale):0;
  rider.trafficKick={position:rider.position,x:x*factor,z:z*factor,lift};
  return true;
}

/** @param {Rider} rider @param {number[]} step @param {number} dt @param {boolean} grounded */
export function advanceTrafficImpact(rider,step,dt,grounded) {
  const kick=rider.trafficKick;
  if(!kick) return;
  if(kick.position!==rider.position) {rider.trafficKick=null;return;}
  step[0]+=kick.x*dt;
  step[2]+=kick.z*dt;
  const drag=Math.exp(-(grounded?rules.drag:rules.airDrag)*dt);
  kick.x*=drag;kick.z*=drag;
  if(!kick.lift && Math.hypot(kick.x,kick.z)<rules.stop) rider.trafficKick=null;
}
