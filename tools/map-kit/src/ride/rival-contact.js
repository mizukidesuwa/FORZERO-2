// @ts-check
import { clamp } from '../core/math.js';
import { rivalRules } from '../data/race.js';
import { onlineContactRules as footprintRules } from '../data/traffic.js';
import { applyRiderContactImpulse, riderBodyDimensions, riderContactNormal, riderFootprint } from './rider-contact.js';

const rules = rivalRules.contact;

/** @typedef {import('./rider-contact.js').ContactRider & { startProtected?: boolean, contactImpulse?: number }} RivalBody */
/** @typedef {RivalBody & { id: string }} RivalContactPeer */
/** @typedef {{ dvx: number, dvz: number, speedLoss: number, strength: number }} RivalImpact */
/** @typedef {(id: string, impact: RivalImpact, time: number) => void} ReceiveRivalImpact */

/** @param {RivalBody} body @param {RivalBody} peer @param {number} x @param {number} z @param {number} y */
export function rivalContactAt(body, peer, x = body.position[0], z = body.position[2], y = body.position[1]) {
  if (body.startProtected || peer.startProtected || Math.abs(y - peer.position[1]) > footprintRules.maxHeightGap ||
      Math.abs(x - peer.position[0]) > footprintRules.nearDistance || Math.abs(z - peer.position[2]) > footprintRules.nearDistance) return null;
  return riderContactNormal(riderFootprint(body, x, z), riderFootprint(peer));
}

/** @param {RivalBody} first @param {RivalBody} second @param {{ nx: number, nz: number }} normal */
export function rivalImpact(first, second, { nx, nz }) {
  // A stacked start or a recovery can put two riders at the same point without an impact.
  if (Math.hypot(first.position[0] - second.position[0], first.position[2] - second.position[2]) <= footprintRules.coincidentDistance) return null;
  const facingFirst = Math.cos(first.heading) * nx + Math.sin(first.heading) * nz;
  const facingSecond = Math.cos(second.heading) * nx + Math.sin(second.heading) * nz;
  const closingFirst = -(first.speed * facingFirst + (first.contactDrift?.[0] ?? 0) * nx + (first.contactDrift?.[1] ?? 0) * nz);
  const closingSecond = second.speed * facingSecond + (second.contactDrift?.[0] ?? 0) * nx + (second.contactDrift?.[1] ?? 0) * nz;
  const approach = closingFirst + closingSecond;
  if (!(approach >= rules.minimumApproach)) return null;

  const strength = clamp(approach / rules.fullImpactSpeed, 0, 1);
  const side = 1 - Math.max(facingFirst ** 2, facingSecond ** 2);
  const initiative = clamp((closingFirst - closingSecond) / approach, -1, 1);
  const firstMass = riderBodyDimensions(first.vehicle).mass, secondMass = riderBodyDimensions(second.vehicle).mass;
  const impulse = Math.min(rules.maxImpulse, (1 + rules.restitution) * approach / (1 / firstMass + 1 / secondMass) +
    rules.sideKick * side * strength);
  const baseScrub = rules.speedScrub * strength, sideScrub = rules.sideSpeedScrub * strength * side * .5;
  return {
    first: { dvx: nx * impulse / firstMass, dvz: nz * impulse / firstMass, speedLoss: baseScrub + sideScrub * (1 - initiative), strength },
    second: { dvx: -nx * impulse / secondMass, dvz: -nz * impulse / secondMass, speedLoss: baseScrub + sideScrub * (1 + initiative), strength },
  };
}

/**
 * @param {RivalBody} rider @param {number} x @param {number} z @param {number} y
 * @param {RivalContactPeer[]} rivals @param {(x: number, z: number) => boolean} mayRide
 * @param {number} time @param {ReceiveRivalImpact | null} [receive] @returns {[number, number, boolean]}
 */
export function resolveRivalContacts(rider, x, z, y, rivals, mayRide, time, receive) {
  for (const peer of rivals) {
    const contact = rivalContactAt(rider, peer, x, z, y);
    if (!contact) continue;
    const impact = rivalImpact(rider, peer, contact);
    const hit = impact && applyRiderContactImpulse(rider, peer.id, impact.first.dvx, impact.first.dvz, time);
    if (hit && impact) {
      rider.speed *= 1 - impact.first.speedLoss;
      rider.contactImpulse = Math.max(rider.contactImpulse ?? 0, impact.first.strength);
      receive?.(peer.id, impact.second, time);
    }

    // Resolve a new overlap only on rideable ground. Already interleaved riders can ride out.
    if (!rivalContactAt(rider, peer)) {
      const clearX = x + contact.nx * (contact.penetration + footprintRules.clearance);
      const clearZ = z + contact.nz * (contact.penetration + footprintRules.clearance);
      if (mayRide(clearX, clearZ)) return [clearX, clearZ, true];
      return [rider.position[0], rider.position[2], true];
    }
    if (hit) return [x, z, true];
  }
  return [x, z, false];
}
