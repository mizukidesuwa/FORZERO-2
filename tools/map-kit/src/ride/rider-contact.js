// @ts-check
import { clamp } from '../core/math.js';
import { onlineContactRules as rules } from '../data/traffic.js';

/** @typedef {{position:number[], heading:number, speed:number, vehicle:string}} ContactBody */
/** @typedef {ContactBody & {id:string, poseAt?:number}} ContactPeer */
/** @typedef {ContactBody & {
 *   riderContactUntil?:Map<string, number>, contactDrift?:[number,number]|null,
 *   collidedAt?:number, collisionCount?:number
 * }} ContactRider */
/** @typedef {{x:number,z:number,fx:number,fz:number,halfLength:number,halfWidth:number}} Footprint */
/** @typedef {(id:string,dvx:number,dvz:number,now:number)=>void} SendRiderContact */

/** @param {string} vehicle */
export function riderBodyDimensions(vehicle) {
  return rules.bodies[/** @type {keyof typeof rules.bodies} */ (vehicle)]??rules.bodies.bike;
}

/** @param {ContactBody} body @param {number} [x] @param {number} [z] @returns {Footprint} */
export function riderFootprint(body,x=body.position[0],z=body.position[2]) {
  const {front,rear,halfWidth}=riderBodyDimensions(body.vehicle);
  const fx=Math.cos(body.heading), fz=Math.sin(body.heading), center=(front-rear)/2;
  return {x:x+fx*center,z:z+fz*center,fx,fz,halfLength:(front+rear)/2,halfWidth};
}

/** @param {Footprint} a @param {Footprint} b */
export function riderContactNormal(a,b) {
  let penetration=Infinity,nx=0,nz=0;
  const dx=a.x-b.x,dz=a.z-b.z;
  for (const [ax,az] of [[a.fx,a.fz],[-a.fz,a.fx],[b.fx,b.fz],[-b.fz,b.fx]]) {
    const extentA=a.halfLength*Math.abs(ax*a.fx+az*a.fz)+a.halfWidth*Math.abs(az*a.fx-ax*a.fz);
    const extentB=b.halfLength*Math.abs(ax*b.fx+az*b.fz)+b.halfWidth*Math.abs(az*b.fx-ax*b.fz);
    const projection=dx*ax+dz*az;
    const depth=extentA+extentB-Math.abs(projection);
    if (depth<=0) return null;
    if (depth<penetration) {
      penetration=depth;
      const sign=projection<0?-1:1;
      nx=ax*sign;
      nz=az*sign;
    }
  }
  return {nx,nz,penetration};
}

/** @param {ContactRider} rider @param {string} peerId @param {number} dvx @param {number} dvz @param {number} now */
export function applyRiderContactImpulse(rider,peerId,dvx,dvz,now) {
  const cooldowns=rider.riderContactUntil??=new Map();
  if (now<(cooldowns.get(peerId)??-Infinity)) return false;
  cooldowns.set(peerId,now+rules.contactCooldownMs);
  const fx=Math.cos(rider.heading), fz=Math.sin(rider.heading);
  const forward=dvx*fx+dvz*fz;
  rider.speed=clamp(rider.speed+forward,-rules.maxSpeed,rules.maxSpeed);
  const drift=rider.contactDrift??=[0,0];
  drift[0]+=dvx-forward*fx;
  drift[1]+=dvz-forward*fz;
  const speed=Math.hypot(...drift);
  if (speed>rules.maxImpulse) {
    drift[0]*=rules.maxImpulse/speed;
    drift[1]*=rules.maxImpulse/speed;
  }
  rider.collidedAt=now;
  rider.collisionCount=(rider.collisionCount??0)+1;
  return true;
}

/** @param {ContactRider} rider @param {number[]} step @param {number} dt */
export function advanceRiderContactDrift(rider,step,dt) {
  const drift=rider.contactDrift;
  if (!drift) return;
  step[0]+=drift[0]*dt;
  step[2]+=drift[1]*dt;
  const decay=Math.exp(-rules.driftDecay*dt);
  drift[0]*=decay;
  drift[1]*=decay;
  if (Math.hypot(...drift)<rules.driftStop) rider.contactDrift=null;
}

/**
 * @param {ContactRider} rider @param {number} x @param {number} z @param {number} y
 * @param {ContactPeer[]} peers @param {(x:number,z:number)=>boolean} mayRide
 * @param {number} now @param {SendRiderContact} [send]
 * @returns {[number,number,boolean]}
 */
export function resolveOnlineRiderContacts(rider,x,z,y,peers,mayRide,now,send) {
  const previous=riderFootprint(rider);
  let hit=false;
  for (const peer of peers) {
    const [px,py,pz]=peer.position;
    if (Math.abs(py-y)>rules.maxHeightGap || Math.abs(x-px)>rules.nearDistance || Math.abs(z-pz)>rules.nearDistance) continue;
    if (peer.poseAt!==undefined && now-peer.poseAt>rules.packetAgeMs) continue;
    const other=riderFootprint(peer);
    const target=riderFootprint(rider,x,z);
    const contact=riderContactNormal(target,other);
    if (!contact) continue;
    const {nx,nz,penetration}=contact;
    const overlapped=riderContactNormal(previous,other);
    const coincident=Math.hypot(previous.x-other.x,previous.z-other.z)<=rules.coincidentDistance;
    if (!coincident) {
      const drift=rider.contactDrift;
      const vx=target.fx*rider.speed+(drift?.[0]??0)-other.fx*peer.speed;
      const vz=target.fz*rider.speed+(drift?.[1]??0)-other.fz*peer.speed;
      const approach=-(vx*nx+vz*nz);
      if (approach>=rules.minimumApproach) {
        const mass=riderBodyDimensions(rider.vehicle).mass, otherMass=riderBodyDimensions(peer.vehicle).mass;
        const impulse=Math.min(rules.maxImpulse,(1+rules.restitution)*approach/(1/mass+1/otherMass));
        if (applyRiderContactImpulse(rider,peer.id,nx*impulse/mass,nz*impulse/mass,now)) {
          send?.(peer.id,-nx*impulse/otherMass,-nz*impulse/otherMass,now);
          hit=true;
        }
      }
    }
    // An overlap received from the network may already put the rider against a wall.
    // Let the input move the rider out without rolling back into the remote pose.
    if (overlapped) continue;
    const separation=penetration+rules.clearance;
    const clearX=x+nx*separation,clearZ=z+nz*separation;
    if (mayRide(clearX,clearZ)) {
      x=clearX;
      z=clearZ;
    } else {
      [x,,z]=rider.position;
    }
    hit=true;
  }
  return [x,z,hit];
}
